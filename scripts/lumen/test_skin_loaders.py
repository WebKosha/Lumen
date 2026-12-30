"""Regression checks on the actual skin JARs bundled by Lumen. No downloads."""
import hashlib
import io
import json
import os
from pathlib import Path
import tomllib
import unittest
import zipfile


DEFAULT = Path(__file__).resolve().parents[2] / 'program_info' / 'skin-loaders.zip'


class SkinLoaderMetadataTest(unittest.TestCase):
    def setUp(self):
        self.bundle = zipfile.ZipFile(os.environ.get('LUMEN_TEST_SKIN_ARCHIVE', DEFAULT))
        self.addCleanup(self.bundle.close)
        self.manifest = json.loads(self.bundle.read('manifest.json'))
        self.entries = self.manifest['entries']

    def test_complete_catalog_and_each_loader_descriptor(self):
        self.assertIsNone(self.bundle.testzip())
        self.assertEqual(self.manifest['omissions'], [])
        self.assertEqual(self.manifest['schema'], 1)
        self.assertEqual(len(self.entries), len({(e['loader'], e['minecraft']) for e in self.entries}))
        engine = self.manifest['engine']
        self.assertEqual(hashlib.sha256(self.bundle.read(engine['path'])).hexdigest(), engine['sha256'])
        paths = {'manifest.json', engine['path']}
        for entry in self.entries:
            version, loader = entry['minecraft'], entry['loader']
            with self.subTest(loader=loader, minecraft=version):
                prefix = f'adapters/{loader}/{version}/'
                self.assertEqual(entry['path'], prefix + 'adapter.properties')
                paths.add(entry['path'])
                data = self.bundle.read(entry['path'])
                self.assertEqual(hashlib.sha256(data).hexdigest(), entry['sha256'])
                rules = dict(line.split('=', 1) for line in data.decode('ascii').splitlines())
                self.assertEqual((rules['loader'], rules['minecraftVersion']), (loader, version))
                if entry['kind'] == 'launcher-bootstrap':
                    self.assertEqual(loader, 'forge')
                    self.assertLess(tuple(map(int, version.split('.'))), (1, 16))
                    self.assertNotIn('jar', entry)
                    continue
                self.assertEqual(entry['kind'], 'loader-mod')
                self.assertEqual(entry['jar'], prefix + 'lumen-local-skins.jar')
                paths.add(entry['jar'])
                jar = self.bundle.read(entry['jar'])
                self.assertEqual(hashlib.sha256(jar).hexdigest(), entry['jarSha256'])
                with zipfile.ZipFile(io.BytesIO(jar)) as mod:
                    self.assertIsNone(mod.testzip())
                    self.assertEqual(mod.read('lumen-adapter.properties'), data)
                    if loader in ('fabric', 'legacy-fabric'):
                        meta = json.loads(mod.read('fabric.mod.json'))
                        self.assertEqual(meta['version'], self.manifest['version'])
                        self.assertEqual(meta['depends']['minecraft'], version)
                        self.assertEqual(meta['id'], 'lumen_local_skins')
                    elif version == '1.12.2':
                        self.assertIn(b'FMLCorePlugin:', mod.read('META-INF/MANIFEST.MF'))
                    else:
                        neo = loader == 'neoforge' and tuple(map(int, version.split('.'))) >= (1, 20, 5)
                        name = 'META-INF/neoforge.mods.toml' if neo else 'META-INF/mods.toml'
                        meta = tomllib.loads(mod.read(name).decode('utf-8'))['mods'][0]
                        self.assertEqual(meta['modId'], 'lumen_local_skins')
                        self.assertEqual(meta['version'], self.manifest['version'])
        self.assertCountEqual(self.bundle.namelist(), paths)

    def test_all_forge_mods_have_one_root_pack_descriptor(self):
        checked = set()
        for entry in self.entries:
            if entry['loader'] not in ('forge', 'neoforge') or entry['kind'] != 'loader-mod':
                continue
            version = entry['minecraft']
            with self.subTest(loader=entry['loader'], minecraft=version):
                jar = self.bundle.read(entry['jar'])
                self.assertEqual(hashlib.sha256(jar).hexdigest(), entry['jarSha256'])
                with zipfile.ZipFile(io.BytesIO(jar)) as mod:
                    self.assertEqual(mod.namelist().count('pack.mcmeta'), 1)
                    pack = json.loads(mod.read('pack.mcmeta'))['pack']
                    self.assertTrue(pack['description'].strip())
                    if tuple(map(int, version.split('.'))) >= (1, 21, 9):
                        self.assertNotIn('supported_formats', pack)
                        self.assertNotIn('pack_format', pack)
                        for key in ('min_format', 'max_format'):
                            self.assertEqual(len(pack[key]), 2)
                            self.assertTrue(all(isinstance(v, int) and v >= 0 for v in pack[key]))
                        self.assertLessEqual(pack['min_format'], pack['max_format'])
                        # This one descriptor is parsed as both resources and data.
                        # The data reader requires legacy fields below format 82.
                        self.assertGreaterEqual(pack['min_format'][0], 82)
                        if version in ('1.21.9', '1.21.10', '1.21.11'):
                            expected = [94, 1] if version == '1.21.11' else [88, 0]
                            self.assertEqual(pack['min_format'], expected)
                            self.assertEqual(pack['max_format'], expected)
                    else:
                        self.assertGreater(pack['pack_format'], 0)
                    # Vanilla 1.21.1 uses 34 for resources, 48 for data. Forge
                    # reads the same mod on both the client and integrated server.
                    if version == '1.21.1':
                        self.assertEqual(pack['pack_format'], 34)
                        self.assertEqual(pack['supported_formats'], [34, 48])
                        checked.add(entry['loader'])
        self.assertEqual(checked, {'forge', 'neoforge'})


if __name__ == '__main__':
    unittest.main()
