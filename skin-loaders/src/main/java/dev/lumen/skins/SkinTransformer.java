// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;
import java.lang.instrument.ClassFileTransformer;
import java.security.ProtectionDomain;
import java.util.*;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;

public final class SkinTransformer implements ClassFileTransformer {
    private final Properties rules;
    public SkinTransformer(Properties rules){this.rules=rules;}
    @Override public byte[] transform(ClassLoader loader,String name,Class<?> type,ProtectionDomain domain,byte[] bytes){
        if(name==null||!Arrays.asList(rules.getProperty("player","").split("\\|")).contains(name))return null;
        try{
            ClassNode node=new ClassNode();new ClassReader(bytes).accept(node,0);int changed=0;
            for(MethodNode method:node.methods){
                if((method.access&Opcodes.ACC_STATIC)!=0||!method.desc.startsWith("()L"))continue;
                String kind=null;
                if(Arrays.asList(rules.getProperty("skinMethods","").split("\\|")).contains(method.name))kind=rules.getProperty("kind","texture");
                if(Arrays.asList(rules.getProperty("modelMethods","").split("\\|")).contains(method.name))kind="model";
                if(kind==null)continue;
                // Exact return type restricts the patch to the verified accessor.
                String returned=Type.getReturnType(method.desc).getInternalName();
                if(kind.equals("model")?!returned.equals("java/lang/String"):!Arrays.asList(rules.getProperty("skinReturns","").split("\\|")).contains(returned))continue;
                for(AbstractInsnNode instruction=method.instructions.getFirst();instruction!=null;instruction=instruction.getNext()){
                    if(instruction.getOpcode()!=Opcodes.ARETURN)continue;
                    InsnList hook=new InsnList();hook.add(new VarInsnNode(Opcodes.ALOAD,0));hook.add(new LdcInsnNode(kind));
                    hook.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"dev/lumen/skins/Fallback","wrap","(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/Object;",false));
                    hook.add(new TypeInsnNode(Opcodes.CHECKCAST,returned));method.instructions.insertBefore(instruction,hook);changed++;
                }
            }
            if(changed==0)return null;
            ClassWriter writer=new ClassWriter(ClassWriter.COMPUTE_MAXS);node.accept(writer);
            System.out.println("[Lumen skins] Fallback render adapter: "+name+" ("+changed+" returns)");
            return writer.toByteArray();
        }catch(RuntimeException error){System.out.println("[Lumen skins] Leaving unknown bytecode unchanged: "+name);return null;}
    }
}
