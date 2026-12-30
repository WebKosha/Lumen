#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build Java-8-compatible fallback engine and explicit per-game/loader adapters.

Emits per-game loader mods and explicit bootstrap adapters for older Forge.
Contains no Minecraft code. Fabric names use published per-version Yarn tables;
Forge accessor families are experimental and not a claim of in-game validation.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import subprocess
import urllib.request
import uuid
import zipfile

SOURCE = Path(__file__).resolve().parents[2]
VERSION = '1.1.1'


# Minecraft version.json pack_version (client resources, server data). The
# release values are recorded in https://github.com/misode/mcmeta/tree/summary/versions
# Pin the supported releases: never silently guess a new game's pack schema.
PACK_FORMATS = {
    '1.12.2': (3, 3),
    '1.16': (5, 5), '1.16.1': (5, 5),
    '1.16.2': (6, 6), '1.16.3': (6, 6), '1.16.4': (6, 6), '1.16.5': (6, 6),
    '1.17': (7, 7), '1.17.1': (7, 7),
    '1.18': (8, 8), '1.18.1': (8, 8), '1.18.2': (8, 9),
    '1.19': (9, 10), '1.19.1': (9, 10), '1.19.2': (9, 10),
    '1.19.3': (12, 10), '1.19.4': (13, 12),
    '1.20': (15, 15), '1.20.1': (15, 15), '1.20.2': (18, 18),
    '1.20.3': (22, 26), '1.20.4': (22, 26), '1.20.5': (32, 41), '1.20.6': (32, 41),
    '1.21': (34, 48), '1.21.1': (34, 48), '1.21.2': (42, 57), '1.21.3': (42, 57),
    '1.21.4': (46, 61), '1.21.5': (55, 71), '1.21.6': (63, 80),
    '1.21.7': (64, 81), '1.21.8': (64, 81),
    '1.21.9': ((69, 0), (88, 0)), '1.21.10': ((69, 0), (88, 0)), '1.21.11': ((75, 0), (94, 1)),
    '26.1': ((84, 0), (101, 1)), '26.1.1': ((84, 0), (101, 1)), '26.1.2': ((84, 0), (101, 1)),
    '26.2': ((88, 0), (107, 1)), '26.3': ((97, 1), (121, 0)),
    '26.4': ((104, 0), (129, 0)), '26.4.1': ((104, 0), (129, 0)),
}


def forge_pack_metadata(version):
    # Forge discovers even a code-only mod as both a resource pack and a data
    # pack. Both readers must accept the same root file, including in a world.
    resource, data = PACK_FORMATS[version]
    pack = {'description': 'Lumen local skins'}
    if isinstance(resource, tuple):  # 1.21.9+ uses major/minor bounds
        # 1.21.9–11: resource formats 69/75 are new for resources but legacy
        # for data (<82). A range starting there would both require and forbid
        # supported_formats. Follow Forge's own code-only mod descriptor on
        # these versions: the hidden client resources use the loader's wrapper
        # pack, while the data pack is registered under the mod's own name.
        minimum = data if resource[0] < 82 else resource
        pack.update(min_format=minimum, max_format=data)
    else:
        pack['pack_format'] = resource
        if resource != data:
            if tuple(map(int, version.split('.'))) >= (1, 20, 2):
                pack['supported_formats'] = sorted((resource, data))
            else:
                pack['forge:resource_pack_format'] = resource
                pack['forge:data_pack_format'] = data
    return json.dumps({'pack': pack}, separators=(',', ':')).encode('utf-8')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def relocate(data):
    """Relocate ASM constant-pool UTF8 names without changing method bytecode.

    Do not export an agent's private ASM on the bootstrap namespace used by
    Minecraft's loaders. It must not replace their own ASM libraries.
    """
    count = struct.unpack_from('>H', data, 8)[0]
    out = bytearray(data[:10]); offset = 10; index = 1
    sizes = {3:4,4:4,5:8,6:8,7:2,8:2,9:4,10:4,11:4,12:4,15:3,16:2,17:4,18:4,19:2,20:2}
    while index < count:
        tag=data[offset];out.append(tag);offset+=1
        if tag == 1:
            length=struct.unpack_from('>H',data,offset)[0];offset+=2
            text=data[offset:offset+length];offset+=length
            text=text.replace(b'org/objectweb/asm',b'dev/lumen/skins/shaded/asm').replace(b'org.objectweb.asm',b'dev.lumen.skins.shaded.asm')
            out.extend(struct.pack('>H',len(text)));out.extend(text)
        else:
            size=sizes[tag];out.extend(data[offset:offset+size]);offset+=size
            if tag in (5,6):index+=1
        index+=1
    out.extend(data[offset:]);return bytes(out)


def fetch(url, cache):
    path = cache / (digest(url.encode()) + '.cache')
    if path.is_file():
        return path.read_bytes()
    request = urllib.request.Request(url, headers={'User-Agent': f'Lumen/{VERSION} (skin adapter build)'})
    with urllib.request.urlopen(request, timeout=40) as response:
        data = response.read(24 * 1024 * 1024 + 1)
    if len(data) > 24 * 1024 * 1024:
        raise ValueError('Build dependency exceeded its size bound')
    path.write_bytes(data)
    return data


def yarn(version, legacy, cache):
    meta = 'https://meta.legacyfabric.net' if legacy else 'https://meta.fabricmc.net'
    maven = 'https://maven.legacyfabric.net' if legacy else 'https://maven.fabricmc.net'
    releases = json.loads(fetch(meta + '/v2/versions/yarn/' + version, cache))
    if not releases:
        raise ValueError('No published Yarn mappings')
    group, artifact, build = releases[0]['maven'].split(':')
    url = f'{maven}/{group.replace(".", "/")}/{artifact}/{build}/{artifact}-{build}-v2.jar'
    data = fetch(url, cache)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        tiny = archive.read('mappings/mappings.tiny').decode()
    # Some early 1.14 Yarn v2 artifacts have swapped namespace data despite the
    # header. Determine direction from actual class names, then remap descriptors.
    reverse=any(re.match(r'c\tnet/minecraft/client/network/AbstractClientPlayerEntity\tnet/minecraft/class_\d+',line) for line in tiny.splitlines())
    classes = {}
    current = None
    for line in tiny.splitlines():
        parts = line.split('\t')
        if line.startswith('c\t'):
            current = {'id': parts[2] if reverse else parts[1], 'name': parts[1] if reverse else parts[2], 'methods': []}
            classes[current['name']] = current
        elif line.startswith('\tm\t') and current:
            current['methods'].append({'desc': parts[2], 'id': parts[4] if reverse else parts[3], 'name': parts[3] if reverse else parts[4]})
    if reverse:
        for c in classes.values():
            for m in c['methods']:
                m['desc']=re.sub(r'L([^;]+);',lambda match:'L'+classes.get(match[1],{'id':match[1]})['id']+';',m['desc'])

    def cls(suffix):
        return next(c for name, c in classes.items() if name.endswith('/' + suffix))

    def method(c, names, desc=None):
        return '|'.join(dict.fromkeys(m['id'] for m in c['methods'] if m['name'] in names and (desc is None or m['desc'] == desc)))

    def all_methods(names, desc=None):
        return '|'.join(dict.fromkeys(m['id'] for c in classes.values() for m in c['methods'] if m['name'] in names and (desc is None or m['desc'] == desc)))

    resource = cls('Identifier')
    mc = cls('MinecraftClient')
    targets = [c for name, c in classes.items() if name.endswith(('/AbstractClientPlayerEntity', '/PlayerListEntry'))]
    getters = []
    models = []
    for target in targets:
        for m in target['methods']:
            if m['desc'].startswith('()L') and m['name'] in {'getSkinTextures', 'getSkinTexture', 'getSkinId', 'getSkinTextureId'}:
                getters.append(m)
            if m['desc'] == '()Ljava/lang/String;' and m['name'] in {'getModel', 'getModelName', 'getSkinModel'}:
                models.append(m['id'])
    if not getters:
        raise ValueError('No mapped skin accessor')
    result = {
        'schema': '1', 'minecraftVersion': version,
        'player': '|'.join(c['id'] for c in targets),
        'skinMethods': '|'.join(dict.fromkeys(g['id'] for g in getters)),
        'skinReturns': '|'.join(dict.fromkeys(g['desc'][3:-1] for g in getters)),
        'kind': 'texture' if getters[0]['desc'] == f'()L{resource["id"]};' else 'record',
        'profile': all_methods({'getGameProfile', 'getProfile'}, '()Lcom/mojang/authlib/GameProfile;'),
        'minecraft': mc['id'], 'resource': resource['id'],
        'instance': method(mc, {'getInstance'}, f'()L{mc["id"]};'),
        'textureManager': method(mc, {'getTextureManager'}),
        'register': method(cls('TextureManager'), {'registerTexture', 'registerDynamicTexture', 'registerTextureProvider'}),
        'dynamic': cls('NativeImageBackedTexture')['id'],
        'textureApi': 'legacy' if legacy else 'native',
        'resourceParse': method(resource, {'of', 'tryParse'}, f'(Ljava/lang/String;)L{resource["id"]};') or 'none',
        'texturePath': all_methods({'texturePath', 'getTexturePath'}) or 'texturePath',
    }
    if models:
        result['modelMethods'] = '|'.join(models)
        result['textureGetter'] = result['skinMethods']
    if not legacy:
        result['nativeImage'] = cls('NativeImage')['id']
        result['nativeRead'] = method(cls('NativeImage'), {'read'}, f'(Ljava/io/InputStream;)L{cls("NativeImage")["id"]};')
    return result, {'url': url, 'sha256': digest(data)}


def forge(version):
    nums = tuple(map(int, version.split('.')))
    modern = nums >= (1, 17)
    record = nums >= (1, 20, 2)
    before15 = nums < (1, 15)
    player = 'net/minecraft/client/player/AbstractClientPlayer' if modern else ('net/minecraft/client/entity/AbstractClientPlayer' if before15 else 'net/minecraft/client/entity/player/AbstractClientPlayerEntity')
    info = 'net/minecraft/client/multiplayer/PlayerInfo' if modern else 'net/minecraft/client/network/NetworkPlayerInfo'
    resource = 'net/minecraft/resources/ResourceLocation' if modern else 'net/minecraft/util/ResourceLocation'
    returned = 'net/minecraft/client/resources/PlayerSkin' if record else resource
    if nums >= (1, 21, 9):
        returned = 'net/minecraft/world/entity/player/PlayerSkin'
    return {
        'schema': '1', 'minecraftVersion': version, 'player': player + '|' + info,
        'skinMethods': 'getSkin|m_294544_' if record else ('getSkinTextureLocation|m_108560_' if modern else 'getLocationSkin|func_110306_p|func_178837_g'),
        'skinReturns': returned, 'kind': 'record' if record else 'texture',
        'profile': 'getGameProfile|getProfile|func_146103_bH|func_178845_a|m_36316_|m_105312_',
        'modelMethods': '' if record else 'getModelName|getSkinType|func_175154_l|func_178851_f|m_108583_',
        'textureGetter': 'getSkinTextureLocation|getLocationSkin|func_110306_p|func_178837_g|m_108560_',
        'minecraft': 'net/minecraft/client/Minecraft', 'resource': resource,
        'instance': 'getInstance|getMinecraft|func_71410_x|m_91087_',
        'textureManager': 'getTextureManager|func_110434_K|m_91097_',
        'register': 'register|loadTexture|func_110579_a|m_118495_',
        'dynamic': 'net/minecraft/client/renderer/texture/DynamicTexture',
        'nativeImage': 'com/mojang/blaze3d/platform/NativeImage', 'nativeRead': 'read|m_85058_',
        'textureApi': 'legacy' if nums < (1, 13) else 'native', 'resourceParse': 'parse|tryParse|m_135820_|m_340282_',
        'texturePath': 'texturePath',
    }


def unobfuscated(version):
    result = forge('1.21.11')
    result.update(minecraftVersion=version, skinMethods='getSkin', modelMethods='',
                  skinReturns='net/minecraft/world/entity/player/PlayerSkin', resource='net/minecraft/resources/Identifier',
                  resourceParse='parse', profile='getGameProfile|getProfile', texturePath='texturePath')
    # TextureProvider replaced DynamicTexture in 26.4. Earlier 26.x retains it.
    if tuple(map(int, version.split('.'))) >= (26, 4):
        result.update(textureApi='provider', provider='net/minecraft/client/renderer/texture/Base64TextureProvider2d', register='registerProvider')
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--jdk', type=Path, required=True)
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    args = parser.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    args.work.mkdir(parents=True, exist_ok=True)
    jars = []
    for artifact in ['asm', 'asm-tree']:
        url = f'https://repo.maven.apache.org/maven2/org/ow2/asm/{artifact}/9.9/{artifact}-9.9.jar'
        data = fetch(url, args.cache)
        path = args.work / (artifact + '.jar'); path.write_bytes(data); jars.append(path)
    classes = args.work / 'classes'; classes.mkdir(exist_ok=True)
    java = list((SOURCE / 'skin-loaders/src/main/java').rglob('*.java'))
    subprocess.run([str(args.jdk/'bin/javac.exe'), '--release', '8', '-Xlint:all', '-Werror', '-encoding', 'UTF-8',
                    '-cp', ';'.join(map(str,jars)), '-d', str(classes), *map(str,java)], check=True)
    test_classes=args.work/'test-classes';test_classes.mkdir(exist_ok=True)
    classpath=';'.join(map(str,[classes,*jars]))
    subprocess.run([str(args.jdk/'bin/javac.exe'),'--release','8','-Xlint:all','-Werror','-cp',classpath,'-d',str(test_classes),
                    *map(str,(SOURCE/'skin-loaders/src/test/java').rglob('*.java'))],check=True)
    subprocess.run([str(args.jdk/'bin/java.exe'),'-Xverify:all','-Djava.awt.headless=true','-cp',str(test_classes)+';'+classpath,
                    'dev.lumen.skins.SelfTest',str(args.work/('self-test-'+uuid.uuid4().hex[:8]))],check=True)
    tools=args.work/'tool-classes';tools.mkdir(exist_ok=True)
    subprocess.run([str(args.jdk/'bin/javac.exe'),'--release','8','-cp',str(jars[0]),'-d',str(tools),
                    str(SOURCE/'skin-loaders/src/tool/java/AdapterBuilder.java')],check=True)
    legacy_deps=[]
    for name,url in {
        'forge112.jar':'https://files.minecraftforge.net/maven/net/minecraftforge/forge/1.12.2-14.23.5.2860/forge-1.12.2-14.23.5.2860-universal.jar',
        'launchwrapper.jar':'https://libraries.minecraft.net/net/minecraft/launchwrapper/1.12/launchwrapper-1.12.jar',
    }.items():
        path=args.work/name;path.write_bytes(fetch(url,args.cache));legacy_deps.append(path)
    legacy_classes=args.work/'forge112-classes';legacy_classes.mkdir(exist_ok=True)
    subprocess.run([str(args.jdk/'bin/javac.exe'),'--release','8','-Xlint:all,-path','-Werror','-cp',';'.join(map(str,[classes,*jars,*legacy_deps])),
                    '-d',str(legacy_classes),*map(str,(SOURCE/'skin-loaders/src/forge112/java').rglob('*.java'))],check=True)
    engine = io.BytesIO()
    with zipfile.ZipFile(engine, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        archive.writestr('META-INF/MANIFEST.MF', 'Manifest-Version: 1.0\r\nPremain-Class: dev.lumen.skins.SkinAgent\r\n\r\n')
        for file in classes.rglob('*.class'):
            archive.writestr(file.relative_to(classes).as_posix(),relocate(file.read_bytes()))
        for jar in jars:
            with zipfile.ZipFile(jar) as dependency:
                for file in dependency.namelist():
                    if file.startswith('org/objectweb/asm/') and file.endswith('.class'):
                        archive.writestr(file.replace('org/objectweb/asm','dev/lumen/skins/shaded/asm'),relocate(dependency.read(file)))
        archive.writestr('META-INF/LICENSE-LUMEN', (SOURCE/'LICENSE').read_bytes())
        archive.writestr('META-INF/LICENSE-ASM.txt', (SOURCE/'skin-loaders/ASM-LICENSE.txt').read_bytes())
    engine_bytes = engine.getvalue()
    manifest = json.loads(fetch('https://piston-meta.mojang.com/mc/game/version_manifest_v2.json', args.cache))
    versions = sorted({v['id'] for v in manifest['versions'] if v['type']=='release' and re.fullmatch(r'\d+(?:\.\d+){1,2}',v['id'])
                       and tuple(map(int,v['id'].split('.'))) >= (1,12,2)}, key=lambda s:tuple(map(int,s.split('.'))))
    fabric_games = {v['version'] for v in json.loads(fetch('https://meta.fabricmc.net/v2/versions/game',args.cache))}
    legacy_games = {v['version'] for v in json.loads(fetch('https://meta.legacyfabric.net/v2/versions/game',args.cache))}
    # Only list releases supported by the loader's own metadata, not future guesses.
    forge_xml = fetch('https://files.minecraftforge.net/maven/net/minecraftforge/forge/maven-metadata.xml',args.cache).decode()
    forge_games = {v.split('-')[0] for v in re.findall(r'<version>([^<]+)</version>',forge_xml)}
    neo_xml = fetch('https://maven.neoforged.net/releases/net/neoforged/neoforge/maven-metadata.xml',args.cache).decode()
    neo_builds = re.findall(r'<version>([^<]+)</version>',neo_xml)
    neo_games = set()
    for build in neo_builds:
        parts=build.split('.')
        if len(parts)>2 and parts[0].isdigit() and parts[1].isdigit():
            major,minor=int(parts[0]),int(parts[1])
            neo_games.add(f'1.{major}'+(f'.{minor}' if minor else '') if 20<=major<=21 else f'{major}.{minor}')
    entries=[]; omissions=[]; payload={'engine/lumen-skins.jar':engine_bytes}
    def adapter(version):
        jobs=[]; nums=tuple(map(int,version.split('.')))
        if nums>=(26,1):
            for loader,games in [('fabric',fabric_games),('forge',forge_games),('neoforge',neo_games)]:
                if version in games: jobs.append((loader,unobfuscated(version),{'source':'Unobfuscated Mojang names; experimental render adapter'}))
        else:
            if version in legacy_games or version in fabric_games:
                legacy=version in legacy_games and nums<(1,14)
                try:
                    rules,proof=yarn(version,legacy,args.cache);jobs.append(('legacy-fabric' if legacy else 'fabric',rules,proof))
                except Exception as error:omissions.append({'minecraft':version,'loader':'fabric','reason':str(error)})
            if version in forge_games:jobs.append(('forge',forge(version),{'source':'Forge MCP/SRG/Mojmap accessor families; experimental'}))
            if version in neo_games or version=='1.20.1':
                jobs.append(('neoforge',forge(version),{'source':'NeoForge Mojmap accessor families; experimental'}))
        return version,jobs
    with ThreadPoolExecutor(max_workers=5) as workers:
        futures=[workers.submit(adapter,version) for version in versions]
        for future in as_completed(futures):
            version,jobs=future.result()
            for loader,rules,proof in jobs:
                for required in ['player','skinMethods','skinReturns','profile','minecraft','resource','instance','textureManager','register']:
                    if not rules.get(required):raise ValueError(f'{version}/{loader}: missing {required}')
                rules['loader']=loader
                data=('\n'.join(f'{key}={value}' for key,value in sorted(rules.items()))+'\n').encode('ascii')
                path=f'adapters/{loader}/{version}/adapter.properties';payload[path]=data
                nums=tuple(map(int,version.split('.')))
                mode='coremod' if loader=='forge' and version=='1.12.2' else ('bootstrap' if loader=='forge' and nums<(1,16) else 'mixin')
                mod_file=None
                if mode!='bootstrap':
                    folder=args.work/'adapters'/loader/version;folder.mkdir(parents=True,exist_ok=True)
                    config=folder/'adapter.properties';config.write_bytes(data)
                    subprocess.run([str(args.jdk/'bin/java.exe'),'-cp',';'.join(map(str,[tools,jars[0]])),'AdapterBuilder',str(config),str(folder)],check=True,capture_output=True)
                    mod_bytes=io.BytesIO()
                    with zipfile.ZipFile(mod_bytes,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as mod:
                        manifest_text='Manifest-Version: 1.0\r\n'
                        if mode=='coremod':manifest_text+='FMLCorePlugin: dev.lumen.skins.adapter.CorePlugin\r\n'
                        if mode=='mixin':manifest_text+='MixinConfigs: lumen-skins.mixins.json\r\n'
                        mod.writestr('META-INF/MANIFEST.MF',manifest_text+'\r\n')
                        with zipfile.ZipFile(io.BytesIO(engine_bytes)) as core:
                            for name in core.namelist():
                                if name!='META-INF/MANIFEST.MF':mod.writestr(name,core.read(name))
                        mod.writestr('lumen-adapter.properties',data)
                        if loader in ('forge', 'neoforge'):
                            mod.writestr('pack.mcmeta', forge_pack_metadata(version))
                        for file in (legacy_classes if mode=='coremod' else folder).rglob('*.class'):
                            root=legacy_classes if mode=='coremod' else folder
                            mod.writestr(file.relative_to(root).as_posix(),relocate(file.read_bytes()))
                        if mode=='mixin':
                            mod.writestr('lumen-skins.mixins.json',json.dumps({'required':False,'minVersion':'0.8','package':'dev.lumen.skins.mixin',
                                'compatibilityLevel':'JAVA_8','client':['SkinMixin'],'injectors':{'defaultRequire':0}}))
                        if loader in ('fabric','legacy-fabric'):
                            mod.writestr('fabric.mod.json',json.dumps({'schemaVersion':1,'id':'lumen_local_skins','version':VERSION,
                                'name':'Lumen local skins','description':'Fallback local PNG skins and optional private-LAN exchange.',
                                'environment':'client','license':'GPL-3.0-only','entrypoints':{'client':['dev.lumen.skins.adapter.Entry']},
                                'mixins':['lumen-skins.mixins.json'],'depends':{'fabricloader':'>=0.14.0','minecraft':version}}))
                        elif mode=='mixin':
                            metadata=f'''modLoader="javafml"
loaderVersion="[1,)"
license="GPL-3.0-only"
[[mods]]
modId="lumen_local_skins"
version="{VERSION}"
displayName="Lumen local skins"
description="Fallback local PNG skins and optional private-LAN exchange."
[[mixins]]
config="lumen-skins.mixins.json"
'''
                            mod.writestr('META-INF/neoforge.mods.toml' if loader=='neoforge' and nums>=(1,20,5) else 'META-INF/mods.toml',metadata)
                    mod_file=f'adapters/{loader}/{version}/lumen-local-skins.jar';payload[mod_file]=mod_bytes.getvalue()
                entries.append({'minecraft':version,'loader':loader,'path':path,'sha256':digest(data),
                                'kind':'launcher-bootstrap' if mode=='bootstrap' else 'loader-mod','status':'experimental','evidence':proof,
                                **({'jar':mod_file,'jarSha256':digest(payload[mod_file])} if mod_file else {})})
            print(f'{version}: '+', '.join(job[0] for job in jobs),flush=True)
    catalog={'schema':1,'version':VERSION,'engine':{'path':'engine/lumen-skins.jar','sha256':digest(engine_bytes)},
             'entries':sorted(entries,key=lambda e:(e['loader'],tuple(map(int,e['minecraft'].split('.'))))), 'omissions':omissions}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(args.output,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as archive:
        archive.writestr('manifest.json',json.dumps(catalog,ensure_ascii=False,indent=2))
        for path,data in sorted(payload.items()):archive.writestr(path,data)
    (args.work/'manifest.json').write_text(json.dumps(catalog,ensure_ascii=False,indent=2),'utf-8')
    print(json.dumps({'archive':str(args.output),'adapters':len(entries),'omitted':len(omissions),'sha256':digest(args.output.read_bytes())}),flush=True)


if __name__=='__main__':
    main()
