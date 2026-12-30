// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

public final class Priority {
    private Priority() { }
    public static boolean vanillaDefault(String id){
        if(id==null)return false;
        return id.equals("minecraft:textures/entity/steve.png")||id.equals("minecraft:textures/entity/alex.png")||
            id.matches("minecraft:textures/entity/player/(?:slim|wide)/(?:alex|ari|efe|kai|makena|noor|steve|sunny|zuri)\\.png");
    }
    public static boolean externalProvider(Path gameRoot){
        // Authlib-injector and Ely can be JVM agents, not mods. Yield entirely.
        String args=java.lang.management.ManagementFactory.getRuntimeMXBean().getInputArguments().toString().toLowerCase(Locale.ROOT);
        if(args.contains("authlib-injector")||args.contains("elyby")||args.contains("ely.by")||args.contains("tlskincape"))return true;
        Path mods=gameRoot.resolve("mods");
        if(!Files.isDirectory(mods))return false;
        try(DirectoryStream<Path> files=Files.newDirectoryStream(mods,"*.jar")){
            int scanned=0;
            for(Path file:files){
                if(++scanned>2048)return true; // Unknown oversized setup: fail inert.
                String name=file.getFileName().toString().toLowerCase(Locale.ROOT);
                if(name.matches(".*(?:tlskin|tlauncher|customskinloader|elyby|ely-skin|skinrestorer|skinshuffle|skinlayers-provider).*"))return true;
                if(Files.isSymbolicLink(file))continue;
                try(ZipFile zip=new ZipFile(file.toFile())){
                    for(String marker:new String[]{"customskinloader/CustomSkinLoader.class","org/tlauncher/skin/cape/TLSkinCape.class","net/elytrium/elyby/skin/ElyBySkin.class"})
                        if(zip.getEntry(marker)!=null)return true;
                }catch(IOException ignored){ }
            }
        }catch(IOException error){return true;}
        return false;
    }
}
