// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;

import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.util.*;
import java.util.regex.*;
import javax.imageio.ImageIO;
import javax.imageio.ImageReader;
import javax.imageio.stream.ImageInputStream;

/** Bounded, public PNG data only. No URLs, authlib changes or account secrets. */
public final class SkinData {
    public static final int MAX_PNG = 24576;
    public final UUID player;
    public final boolean slim;
    public final byte[] png;
    public final BufferedImage image;
    public final String hash;
    public final long receivedAt;

    public SkinData(UUID player, boolean slim, byte[] png) throws Exception {
        if (png.length < 33 || png.length > MAX_PNG || png[0] != (byte)137 || png[1] != 80 || png[2] != 78 || png[3] != 71)
            throw new IOException("Invalid PNG length or signature");
        // Canonical launcher PNGs contain no text, ICC profiles or animation.
        // Reject compressed ancillary metadata before any image decoder sees it.
        int cursor=8,chunks=0;boolean end=false;
        while(cursor+12<=png.length){
            int length=ByteBuffer.wrap(png,cursor,4).getInt();
            if(length<0||length>MAX_PNG||cursor+12+length>png.length||++chunks>256)throw new IOException("Invalid PNG chunk");
            String type=new String(png,cursor+4,4,"US-ASCII");
            if(!Arrays.asList("IHDR","IDAT","IEND","sRGB","gAMA","cHRM","pHYs","PLTE","tRNS").contains(type))throw new IOException("Noncanonical PNG metadata");
            if(!type.equals("IDAT")&&length>1024)throw new IOException("Oversized PNG metadata");
            if(chunks==1&&(!type.equals("IHDR")||length!=13||ByteBuffer.wrap(png,cursor+8,4).getInt()!=64||ByteBuffer.wrap(png,cursor+12,4).getInt()!=64))throw new IOException("Invalid skin dimensions");
            cursor+=length+12;
            if(type.equals("IEND")){if(length!=0||cursor!=png.length)throw new IOException("Trailing PNG data");end=true;break;}
        }
        if(!end)throw new IOException("Truncated PNG");
        try (ImageInputStream input = ImageIO.createImageInputStream(new ByteArrayInputStream(png))) {
            Iterator<ImageReader> readers = ImageIO.getImageReadersByFormatName("png");
            if (!readers.hasNext()) throw new IOException("PNG decoder unavailable");
            ImageReader reader = readers.next();
            try {
                reader.setInput(input, true, true);
                if (reader.getWidth(0) != 64 || reader.getHeight(0) != 64) throw new IOException("Not a canonical 64x64 skin");
                this.image = reader.read(0);
            } finally { reader.dispose(); }
        }
        if (image == null) throw new IOException("PNG decoding failed");
        this.player = player; this.slim = slim; this.png = png.clone();
        this.hash = hex(MessageDigest.getInstance("SHA-256").digest(png));
        this.receivedAt = System.nanoTime();
    }

    static String hex(byte[] bytes) {
        StringBuilder out = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) out.append(String.format(Locale.ROOT, "%02x", b & 255));
        return out.toString();
    }
    public static UUID uuid(String input) {
        if (input.matches("[0-9a-fA-F]{32}")) input = input.substring(0,8)+"-"+input.substring(8,12)+"-"+input.substring(12,16)+"-"+input.substring(16,20)+"-"+input.substring(20);
        return UUID.fromString(input);
    }
    static void noLinks(Path path) throws IOException {
        for (Path part = path.toAbsolutePath(); part != null; part = part.getParent())
            if (Files.isSymbolicLink(part) || (Files.exists(part,LinkOption.NOFOLLOW_LINKS) && Files.readAttributes(part,java.nio.file.attribute.BasicFileAttributes.class,LinkOption.NOFOLLOW_LINKS).isOther()))
                throw new IOException("Linked skin paths are unsupported");
    }
    static byte[] bounded(Path path, int limit) throws IOException {
        noLinks(path);
        if (!Files.isRegularFile(path,LinkOption.NOFOLLOW_LINKS) || Files.size(path) > limit) throw new IOException("Skin file is missing or too large");
        try (InputStream in = Files.newInputStream(path); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096]; int read;
            while ((read = in.read(buffer)) != -1) {
                if (out.size() + read > limit) throw new IOException("Skin exceeds the limit");
                out.write(buffer,0,read);
            }
            return out.toByteArray();
        }
    }
    public static SkinData local(Path directory, UUID player) throws Exception {
        String json = new String(bounded(directory.resolve("current.json"),4096),"UTF-8");
        if (!Pattern.compile("\"schema\"\\s*:\\s*1\\s*[,}]").matcher(json).find()) throw new IOException("Unknown skin schema");
        if (!Pattern.compile("\"enabled\"\\s*:\\s*true\\s*[,}]").matcher(json).find()) return null;
        Matcher hash = Pattern.compile("\"sha256\"\\s*:\\s*\"([0-9a-f]{64})\"").matcher(json);
        if (!hash.find()) throw new IOException("Invalid skin checksum");
        String digest=hash.group(1);
        if (!json.contains("\""+digest+".png\"")) throw new IOException("Invalid skin filename");
        SkinData skin=new SkinData(player,json.matches("(?s).*\"model\"\\s*:\\s*\"slim\".*"),bounded(directory.resolve(digest+".png"),MAX_PNG));
        if (!digest.equals(skin.hash)) throw new IOException("Skin checksum mismatch");
        return skin;
    }
}
