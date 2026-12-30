// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;
import java.io.*;
import java.lang.instrument.Instrumentation;
import java.nio.file.*;
import java.util.*;
import java.util.jar.JarFile;

/** Launcher-owned bootstrap, deliberately independent of loader networking APIs.
 * Not an authentication agent: only one client render accessor is transformed.
 */
public final class SkinAgent {
    public static void premain(String ignored,Instrumentation instrumentation){
        try{
            Path descriptor=Paths.get(System.getProperty("lumen.skins.adapter","")).toAbsolutePath();
            byte[] bytes=SkinData.bounded(descriptor,16384);
            Properties rules=new Properties();rules.load(new ByteArrayInputStream(bytes));
            if(!"1".equals(rules.getProperty("schema")))return;
            Path jar=Paths.get(SkinAgent.class.getProtectionDomain().getCodeSource().getLocation().toURI());
            // Bootstrap visibility prevents LaunchClassLoader/Knot isolation from
            // hiding the tiny Object-only bridge from transformed game classes.
            instrumentation.appendToBootstrapClassLoaderSearch(new JarFile(jar.toFile()));
            Class<?> bridge=Class.forName("dev.lumen.skins.Fallback",true,null);
            bridge.getMethod("initialize",Properties.class,Path.class).invoke(null,rules,Paths.get(System.getProperty("lumen.skins.root",".")));
            instrumentation.addTransformer(new SkinTransformer(rules),false);
        }catch(Throwable error){
            if(error instanceof VirtualMachineError)throw (VirtualMachineError)error;
            if(error instanceof ThreadDeath)throw (ThreadDeath)error;
            System.out.println("[Lumen skins] Bootstrap unavailable; original skins kept: "+error.getClass().getSimpleName());
        }
    }
}
