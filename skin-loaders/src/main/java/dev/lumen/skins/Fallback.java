// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;

import java.io.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.function.Supplier;

/** Render-thread bridge. Only the vanilla built-in default is replaceable. */
public final class Fallback {
    private static final Properties RULES=new Properties();
    private static final AtomicBoolean LOGGED=new AtomicBoolean();
    private static final Map<UUID,Object> TEXTURES=new LinkedHashMap<>();
    private static final Map<UUID,String> HASHES=new HashMap<>();
    private static volatile LanExchange lan;
    private static SkinData local;
    private static UUID self;
    private static volatile boolean disabled=true;
    private static boolean initialized;

    public static synchronized void initialize(Properties rules,Path root){
        if(initialized)return;
        initialized=true;
        RULES.putAll(rules);
        if(Priority.externalProvider(root)){System.out.println("[Lumen skins] Yielding to another skin provider.");return;}
        try{
            self=SkinData.uuid(System.getProperty("lumen.skins.player",""));
            if(Boolean.getBoolean("lumen.skins.publish"))local=SkinData.local(root.resolve("config/lumen-skins"),self);
            disabled=false;
            if(Boolean.getBoolean("lumen.skins.lan")){
                try{lan=new LanExchange(self,local,()->disabled);}catch(Exception error){System.out.println("[Lumen skins] LAN unavailable; local skins still work: "+error.getClass().getSimpleName());}
            }
            Runtime.getRuntime().addShutdownHook(new Thread(()->{if(lan!=null)lan.close();},"Lumen skins shutdown"));
        }catch(Exception error){System.out.println("[Lumen skins] Disabled: "+error.getClass().getSimpleName());}
    }

    public static void start(Class<?> anchor){
        try(InputStream input=anchor.getResourceAsStream("/lumen-adapter.properties")){
            if(input==null)return;
            Properties rules=new Properties();rules.load(input);
            initialize(rules,Paths.get(System.getProperty("lumen.skins.root",".")));
        }catch(Exception error){System.out.println("[Lumen skins] Local skin initialization skipped.");}
    }

    public static Object wrap(Object original,Object player,String kind){
        if(disabled||original==null)return original;
        try{
            Object profile=call(player,RULES.getProperty("profile","getGameProfile|func_146103_bH|method_7334"));
            Object uuid=call(profile,"getId|id");if(!(uuid instanceof UUID))return original;
            SkinData skin=self.equals(uuid)?local:(lan==null?null:lan.get((UUID)uuid));
            if(skin==null)return original;
            if(kind.equals("model")){
                // Do not force slim arms when another provider returned a skin.
                Object base=call(player,RULES.getProperty("textureGetter","getLocationSkin|func_110306_p|method_3117"));
                String id=String.valueOf(base);
                if(!id.startsWith("lumen_skins:")&&!Priority.vanillaDefault(id))return original;
                return skin.slim?"slim":"default";
            }
            Object base=kind.equals("record")?skinTexture(original,player.getClass().getClassLoader()):original;
            if(!Priority.vanillaDefault(String.valueOf(base)))return original;
            Object resource=texture(skin,base.getClass(),player.getClass().getClassLoader());
            if(resource==null)return original;
            return kind.equals("record")?replaceRecord(original,resource,skin.slim):resource;
        }catch(Throwable error){
            if(error instanceof ThreadDeath)throw (ThreadDeath)error;
            if(error instanceof VirtualMachineError)throw (VirtualMachineError)error;
            if(LOGGED.compareAndSet(false,true))System.out.println("[Lumen skins] Unsupported render adapter; keeping the original skin: "+error.getClass().getSimpleName());
            return original;
        }
    }
    private static Object call(Object target,String candidates) throws Exception {
        for(String name:candidates.split("\\|")){
            try{return target.getClass().getMethod(name).invoke(target);}catch(NoSuchMethodException ignored){ }
        }
        throw new NoSuchMethodException(candidates);
    }
    private static Class<?> type(ClassLoader loader,String key) throws ClassNotFoundException {
        for(String name:RULES.getProperty(key,"").split("\\|")){
            if(name.isEmpty())continue;
            try{return Class.forName(name.replace('/','.'),true,loader);}catch(ClassNotFoundException ignored){ }
        }
        throw new ClassNotFoundException(key);
    }
    private static Object staticCall(Class<?> type,String candidates,Class<?>[] parameters,Object...args)throws Exception{
        for(String name:candidates.split("\\|")){
            try{return type.getMethod(name,parameters).invoke(null,args);}catch(NoSuchMethodException ignored){ }
        }
        throw new NoSuchMethodException(candidates);
    }
    private static Object skinTexture(Object record,ClassLoader loader)throws Exception{
        Object[] components=components(record);
        Object texture=components[0];
        if(texture instanceof String)throw new IllegalArgumentException("Unknown skin record");
        // Since 26.1 a skin may refer to a ClientAsset.Texture, not an identifier.
        Class<?> resource=type(loader,"resource");
        if(resource.isInstance(texture))return texture;
        for(Method method:texture.getClass().getMethods())
            if(method.getParameterTypes().length==0&&method.getReturnType()==resource&&
                Arrays.asList(RULES.getProperty("texturePath","texturePath").split("\\|")).contains(method.getName()))return method.invoke(texture);
        throw new NoSuchMethodException("Skin asset path");
    }
    private static Object[] components(Object record)throws Exception{
        // Reflective record access keeps this library loadable on Java 8.
        Object[] parts=(Object[])Class.class.getMethod("getRecordComponents").invoke(record.getClass());
        Object[] values=new Object[parts.length];
        for(int i=0;i<parts.length;i++){
            Method accessor=(Method)parts[i].getClass().getMethod("getAccessor").invoke(parts[i]);
            values[i]=accessor.invoke(record);
        }
        return values;
    }
    private static Object replaceRecord(Object record,Object resource,boolean slim)throws Exception{
        Object[] values=components(record);
        Constructor<?> constructor=null;
        for(Constructor<?> c:record.getClass().getConstructors())if(c.getParameterTypes().length==values.length){constructor=c;break;}
        if(constructor==null)throw new NoSuchMethodException("Skin record constructor");
        Class<?>[] types=constructor.getParameterTypes();
        if(types[0].isInstance(resource))values[0]=resource;
        else if(types[0].isInterface()){
            final Object id=resource;
            values[0]=Proxy.newProxyInstance(types[0].getClassLoader(),new Class<?>[]{types[0]},(proxy,method,args)->{
                if(method.getName().equals("toString"))return id.toString();
                if(method.getName().equals("hashCode"))return id.hashCode();
                if(method.getName().equals("equals"))return proxy==args[0];
                return id;
            });
        }else throw new IllegalArgumentException("Unknown texture reference");
        // Preserve URLs, capes and elytra. Only the body and its arm shape change.
        for(int i=1;i<types.length;i++)if(types[i].isEnum()){
            Object[] constants=types[i].getEnumConstants();
            if(constants.length==2)values[i]=constants[slim?0:1]; // vanilla declares SLIM, WIDE
            for(Object value:constants){String name=((Enum<?>)value).name();if(name.equals(slim?"SLIM":"WIDE"))values[i]=value;}
        }
        return constructor.newInstance(values);
    }
    private static Object texture(SkinData skin,Class<?> resourceType,ClassLoader loader)throws Exception{
        Object existing=TEXTURES.get(skin.player);
        if(existing!=null&&skin.hash.equals(HASHES.get(skin.player)))return existing;
        // 64 GPU textures maximum per process. Reuse the same ID if a peer edits
        // their skin, rather than allocating an unbounded sequence of textures.
        if(existing==null&&TEXTURES.size()>=64)return null;
        String id="lumen_skins:lan/"+skin.player.toString().replace("-","");
        Object resource;
        try{resource=resourceType.getConstructor(String.class).newInstance(id);}
        catch(NoSuchMethodException missing){resource=staticCall(resourceType,RULES.getProperty("resourceParse","parse|tryParse|method_60654|method_12829"),new Class<?>[]{String.class},id);}
        Class<?> minecraft=type(loader,"minecraft");
        Object mc=staticCall(minecraft,RULES.getProperty("instance","getInstance|getMinecraft|func_71410_x|method_1551"),new Class<?>[0]);
        Object manager=call(mc,RULES.getProperty("textureManager","getTextureManager|func_110434_K|method_1531"));
        Object texture;
        if(RULES.getProperty("textureApi","").equals("provider")){
            Class<?> provider=type(loader,"provider");
            texture=provider.getConstructor(String.class).newInstance(Base64.getEncoder().encodeToString(skin.png));
        }else{
            Class<?> dynamic=type(loader,"dynamic");
            if(RULES.getProperty("textureApi","").equals("legacy"))texture=dynamic.getConstructor(java.awt.image.BufferedImage.class).newInstance(skin.image);
            else{
                Class<?> nativeImage=type(loader,"nativeImage");
                Object image=staticCall(nativeImage,RULES.getProperty("nativeRead","read|method_4309"),new Class<?>[]{InputStream.class},new ByteArrayInputStream(skin.png));
                try{texture=dynamic.getConstructor(nativeImage).newInstance(image);}
                catch(NoSuchMethodException newer){
                    try{texture=dynamic.getConstructor(Supplier.class,nativeImage).newInstance((Supplier<String>)()->"Lumen local skin",image);}
                    catch(NoSuchMethodException named){texture=dynamic.getConstructor(String.class,nativeImage).newInstance("Lumen local skin",image);}
                }
            }
        }
        boolean registered=false;
        List<String> names=Arrays.asList(RULES.getProperty("register","register|loadTexture|func_110579_a|method_4616").split("\\|"));
        for(Method method:manager.getClass().getMethods()){
            Class<?>[] parameters=method.getParameterTypes();
            if(names.contains(method.getName())&&parameters.length==2&&parameters[0].isInstance(resource)&&parameters[1].isInstance(texture)){
                method.invoke(manager,resource,texture);registered=true;break;
            }
        }
        if(!registered){try{call(texture,"close");}catch(Exception ignored){ }throw new NoSuchMethodException("Texture registration");}
        TEXTURES.put(skin.player,resource);HASHES.put(skin.player,skin.hash);return resource;
    }
}
