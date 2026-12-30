// SPDX-License-Identifier: GPL-3.0-only
import java.io.*;
import java.nio.file.*;
import java.util.*;
import org.objectweb.asm.*;

/** Generate tiny, typed loader entrypoints and RETURN-only mixins.
 * Java core/transformer tests are separate from in-game loader verification.
 */
public final class AdapterBuilder implements Opcodes {
    // A Mixin-owned package cannot contain ordinary loadable entrypoint classes.
    static final String ENTRY="dev/lumen/skins/adapter/Entry", MIXIN="dev/lumen/skins/mixin/SkinMixin";
    static void start(MethodVisitor m){m.visitLdcInsn(Type.getObjectType(ENTRY));m.visitMethodInsn(INVOKESTATIC,"dev/lumen/skins/Fallback","start","(Ljava/lang/Class;)V",false);}
    static void save(Path root,String name,ClassWriter writer)throws Exception{
        Path path=root.resolve(name+".class");Files.createDirectories(path.getParent());Files.write(path,writer.toByteArray());
    }
    static ClassWriter clazz(String name,String...interfaces){
        ClassWriter w=new ClassWriter(ClassWriter.COMPUTE_MAXS);w.visit(V1_8,ACC_PUBLIC,name,null,"java/lang/Object",interfaces);return w;
    }
    static void constructor(ClassWriter w,boolean initialize){
        MethodVisitor m=w.visitMethod(ACC_PUBLIC,"<init>","()V",null,null);m.visitCode();m.visitVarInsn(ALOAD,0);m.visitMethodInsn(INVOKESPECIAL,"java/lang/Object","<init>","()V",false);
        if(initialize)start(m);m.visitInsn(RETURN);m.visitMaxs(0,0);m.visitEnd();
    }
    public static void main(String[] args)throws Exception{
        Properties rules=new Properties();try(InputStream in=Files.newInputStream(Paths.get(args[0]))){rules.load(in);}
        Path out=Paths.get(args[1]);String loader=rules.getProperty("loader");
        ClassWriter entry;
        if(loader.equals("fabric")||loader.equals("legacy-fabric")){
            entry=clazz(ENTRY,"net/fabricmc/api/ClientModInitializer");constructor(entry,false);
            MethodVisitor m=entry.visitMethod(ACC_PUBLIC,"onInitializeClient","()V",null,null);m.visitCode();start(m);m.visitInsn(RETURN);m.visitMaxs(0,0);m.visitEnd();
        }else{
            entry=clazz(ENTRY);constructor(entry,true);
            AnnotationVisitor mod=entry.visitAnnotation(loader.equals("neoforge")&&!rules.getProperty("minecraftVersion").equals("1.20.1")?"Lnet/neoforged/fml/common/Mod;":"Lnet/minecraftforge/fml/common/Mod;",true);
            mod.visit("value","lumen_local_skins");mod.visitEnd();
        }
        entry.visitEnd();save(out,ENTRY,entry);
        ClassWriter mixin=clazz(MIXIN);constructor(mixin,false);
        AnnotationVisitor a=mixin.visitAnnotation("Lorg/spongepowered/asm/mixin/Mixin;",false);
        a.visit("remap",false);a.visit("priority",500);
        AnnotationVisitor targets=a.visitArray("targets");for(String name:rules.getProperty("player").split("\\|"))targets.visit(null,name.replace('/','.'));targets.visitEnd();a.visitEnd();
        mixin.visitAnnotation("Lorg/spongepowered/asm/mixin/Pseudo;",false).visitEnd();
        for(String kind:new String[]{rules.getProperty("kind"),"model"}){
            String methods=rules.getProperty(kind.equals("model")?"modelMethods":"skinMethods","");if(methods.isEmpty())continue;
            String returns=kind.equals("model")?"java/lang/String":rules.getProperty("skinReturns");
            MethodVisitor m=mixin.visitMethod(ACC_PRIVATE,"lumen$"+kind,"(Lorg/spongepowered/asm/mixin/injection/callback/CallbackInfoReturnable;)V",null,null);
            AnnotationVisitor inject=m.visitAnnotation("Lorg/spongepowered/asm/mixin/injection/Inject;",true);
            AnnotationVisitor names=inject.visitArray("method");for(String method:methods.split("\\|"))for(String returned:returns.split("\\|"))names.visit(null,method+"()L"+returned+";");names.visitEnd();
            AnnotationVisitor atArray=inject.visitArray("at");AnnotationVisitor at=atArray.visitAnnotation(null,"Lorg/spongepowered/asm/mixin/injection/At;");at.visit("value","RETURN");at.visitEnd();atArray.visitEnd();
            inject.visit("cancellable",true);inject.visit("require",0);inject.visit("remap",false);inject.visitEnd();
            m.visitCode();m.visitVarInsn(ALOAD,1);m.visitVarInsn(ALOAD,1);m.visitMethodInsn(INVOKEVIRTUAL,"org/spongepowered/asm/mixin/injection/callback/CallbackInfoReturnable","getReturnValue","()Ljava/lang/Object;",false);
            m.visitVarInsn(ALOAD,0);m.visitLdcInsn(kind);m.visitMethodInsn(INVOKESTATIC,"dev/lumen/skins/Fallback","wrap","(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/Object;",false);
            m.visitMethodInsn(INVOKEVIRTUAL,"org/spongepowered/asm/mixin/injection/callback/CallbackInfoReturnable","setReturnValue","(Ljava/lang/Object;)V",false);m.visitInsn(RETURN);m.visitMaxs(0,0);m.visitEnd();
        }
        mixin.visitEnd();save(out,MIXIN,mixin);
    }
}
