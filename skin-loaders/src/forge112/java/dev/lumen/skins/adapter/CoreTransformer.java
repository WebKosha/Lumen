// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins.adapter;
import java.io.*;
import java.util.Properties;
import dev.lumen.skins.Fallback;
import dev.lumen.skins.SkinTransformer;
import net.minecraft.launchwrapper.IClassTransformer;

public final class CoreTransformer implements IClassTransformer {
    private final SkinTransformer transformer;
    public CoreTransformer() throws IOException {
        Fallback.start(CoreTransformer.class);
        Properties rules=new Properties();
        try(InputStream input=CoreTransformer.class.getResourceAsStream("/lumen-adapter.properties")){
            if(input!=null)rules.load(input);
        }
        transformer=new SkinTransformer(rules);
    }
    @Override public byte[] transform(String name,String transformedName,byte[] bytes){
        if(bytes==null)return null;
        byte[] result=transformer.transform(getClass().getClassLoader(),transformedName.replace('.','/'),null,null,bytes);
        return result==null?bytes:result;
    }
}
