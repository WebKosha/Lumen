// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import javax.imageio.ImageIO;

/** Runs without Minecraft, a display, network access or account credentials. */
public final class SelfTest {
    static int assertions;
    static void check(boolean value,String message){if(!value)throw new AssertionError(message);assertions++;}
    public static final class Id {
        final String value;public Id(String value){this.value=value;}@Override public String toString(){return value;}
    }
    public static final class Dynamic {public Dynamic(BufferedImage image){check(image.getWidth()==64,"Decoded texture width");}}
    public static final class Textures {int count;public void register(Id id,Dynamic texture){count++;}}
    public static final class Game {
        static final Game INSTANCE=new Game();final Textures textures=new Textures();
        public static Game getInstance(){return INSTANCE;}public Textures getTextureManager(){return textures;}
    }
    public static final class Profile {
        final UUID id;public Profile(UUID id){this.id=id;}public UUID getId(){return id;}
    }
    public static class Player {
        final Profile profile;
        public Player(UUID id){profile=new Profile(id);}public Profile getGameProfile(){return profile;}
        public Id getSkin(){return new Id("minecraft:textures/entity/steve.png");}
    }
    public static void main(String[] args)throws Exception{
        Path root=Paths.get(args[0]);Files.createDirectories(root.resolve("config/lumen-skins"));
        UUID id=UUID.fromString("11111111-2222-3333-4444-555555555555");
        BufferedImage image=new BufferedImage(64,64,BufferedImage.TYPE_INT_ARGB);
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();ImageIO.write(image,"PNG",bytes);
        SkinData data=new SkinData(id,true,bytes.toByteArray());
        SkinData decoded=LanExchange.decode(LanExchange.encode(data),LanExchange.encode(data).length);
        check(decoded.player.equals(id)&&decoded.slim&&decoded.hash.equals(data.hash),"LAN roundtrip");
        for(byte[] invalid:new byte[][]{new byte[0],new byte[65535],new byte[]{1,2,3,4},Arrays.copyOf(LanExchange.encode(data),24)}){
            boolean rejected=false;try{LanExchange.decode(invalid,invalid.length);}catch(Exception expected){rejected=true;}check(rejected,"Malformed packet must be rejected");
        }
        check(Priority.vanillaDefault("minecraft:textures/entity/steve.png"),"Vanilla Steve is fallback eligible");
        check(Priority.vanillaDefault("minecraft:textures/entity/player/slim/alex.png"),"Modern vanilla fallback");
        for(String custom:new String[]{"skins:abc","tlskincape:texture","minecraft:skins/abcdef","minecraft:textures/entity/player/slim/../../skin.png"})
            check(!Priority.vanillaDefault(custom),"Never override provider or official texture "+custom);
        Files.write(root.resolve("config/lumen-skins/"+data.hash+".png"),data.png);
        Files.write(root.resolve("config/lumen-skins/current.json"),("{\"schema\":1,\"enabled\":true,\"model\":\"slim\",\"sha256\":\""+data.hash+"\",\"image\":\""+data.hash+".png\"}").getBytes("UTF-8"));
        check(SkinData.local(root.resolve("config/lumen-skins"),id).hash.equals(data.hash),"Canonical launcher manifest");
        Properties rules=new Properties();rules.setProperty("profile","getGameProfile");rules.setProperty("minecraft",Game.class.getName());
        rules.setProperty("resource",Id.class.getName());rules.setProperty("dynamic",Dynamic.class.getName());rules.setProperty("textureApi","legacy");
        System.setProperty("lumen.skins.player",id.toString());System.setProperty("lumen.skins.publish","true");
        Fallback.initialize(rules,root);
        Player player=new Player(id);Id vanilla=player.getSkin(),external=new Id("customskinloader:skin");
        Object fallback=Fallback.wrap(vanilla,player,"texture");check(fallback.toString().startsWith("lumen_skins:"),"Local fallback texture registration");
        check(Fallback.wrap(external,player,"texture")==external,"Other provider always wins");
        check(Fallback.wrap(vanilla,new Player(UUID.randomUUID()),"texture")==vanilla,"Unknown LAN peer keeps default");
        check(Fallback.wrap(vanilla,player,"texture")==fallback&&Game.INSTANCE.textures.count==1,"No repeated GPU uploads");
        Properties transformRules=new Properties();transformRules.putAll(rules);
        transformRules.setProperty("player",Player.class.getName().replace('.','/'));transformRules.setProperty("skinMethods","getSkin");
        transformRules.setProperty("skinReturns",Id.class.getName().replace('.','/'));transformRules.setProperty("kind","texture");
        String resource="/"+Player.class.getName().replace('.','/')+".class";
        byte[] original;
        try(InputStream in=SelfTest.class.getResourceAsStream(resource);ByteArrayOutputStream out=new ByteArrayOutputStream()){
            byte[] buffer=new byte[4096];int n;while((n=in.read(buffer))!=-1)out.write(buffer,0,n);original=out.toByteArray();
        }
        byte[] transformed=new SkinTransformer(transformRules).transform(SelfTest.class.getClassLoader(),Player.class.getName().replace('.','/'),null,null,original);
        check(transformed!=null,"Accessor transformer matched");
        Class<?> generated=new ClassLoader(SelfTest.class.getClassLoader()){
            Class<?> verify(){return defineClass(Player.class.getName(),transformed,0,transformed.length);}
        }.verify();
        // Constructor and invocation force JVM bytecode verification with -Xverify:all.
        Object actual=generated.getMethod("getSkin").invoke(generated.getConstructor(UUID.class).newInstance(id));
        check(actual.toString().startsWith("lumen_skins:"),"Verified transformed method executes fallback");
        check(new SkinTransformer(transformRules).transform(null,"com/mojang/authlib/GameProfile",null,null,original)==null,"Authentication classes are never patched");
        Path mods=root.resolve("mods");Files.createDirectories(mods);Files.write(mods.resolve("TLSkinCape-test.jar"),new byte[0]);
        check(Priority.externalProvider(root),"Known provider filename disables Lumen");
        System.out.println("PASS "+assertions+" Java skin-core checks; malformed packets, priority and JVM-verified fallback.");
    }
}
