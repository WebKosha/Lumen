// SPDX-License-Identifier: GPL-3.0-only
package dev.lumen.skins;

import java.io.*;
import java.net.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.function.BooleanSupplier;

/** Optional IPv4 link-local multicast. Never contacts a web service or forwards traffic.
 * Skins are cosmetic, unauthenticated LAN announcements, not player identities.
 */
public final class LanExchange implements AutoCloseable {
    static final int MAGIC=0x4c534b31, PORT=39871, MAX_PEERS=64;
    static final String GROUP="239.255.76.77";
    private final UUID self;
    private final ConcurrentHashMap<UUID,SkinData> peers=new ConcurrentHashMap<>();
    private final BooleanSupplier paused;
    private final SkinData local;
    private volatile boolean open=true;
    private final MulticastSocket socket;
    private final ScheduledExecutorService worker;
    private final List<NetworkInterface> interfaces=new ArrayList<>();

    public static byte[] encode(SkinData skin) throws IOException {
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();
        try(DataOutputStream out=new DataOutputStream(bytes)){
            out.writeInt(MAGIC);out.writeByte(1);out.writeLong(skin.player.getMostSignificantBits());out.writeLong(skin.player.getLeastSignificantBits());
            out.writeBoolean(skin.slim);out.writeShort(skin.png.length);out.write(skin.png);
        }
        return bytes.toByteArray();
    }
    public static SkinData decode(byte[] bytes,int length) throws Exception {
        if(length<24||length>SkinData.MAX_PNG+24||length>bytes.length)throw new IOException("Invalid LAN packet length");
        try(DataInputStream in=new DataInputStream(new ByteArrayInputStream(bytes,0,length))){
            if(in.readInt()!=MAGIC||in.readUnsignedByte()!=1)throw new IOException("Unknown LAN protocol");
            UUID uuid=new UUID(in.readLong(),in.readLong());
            int model=in.readUnsignedByte();if(model>1)throw new IOException("Unknown model");
            int size=in.readUnsignedShort();if(size>SkinData.MAX_PNG||size!=in.available())throw new IOException("Invalid PNG length");
            byte[] png=new byte[size];in.readFully(png);return new SkinData(uuid,model==1,png);
        }
    }
    public LanExchange(UUID self,SkinData local,BooleanSupplier paused) throws Exception {
        this.self=self;this.local=local;this.paused=paused;
        socket=new MulticastSocket(null);
        try {
            socket.setReuseAddress(true);socket.bind(new InetSocketAddress(PORT));socket.setTimeToLive(1);socket.setSoTimeout(1000);
            Enumeration<NetworkInterface> all=NetworkInterface.getNetworkInterfaces();
            InetAddress group=InetAddress.getByName(GROUP);
            while(all.hasMoreElements()){
                NetworkInterface nic=all.nextElement();boolean privateAddress=false;
                for(Enumeration<InetAddress> a=nic.getInetAddresses();a.hasMoreElements();){InetAddress ip=a.nextElement();privateAddress|=ip instanceof Inet4Address&&ip.isSiteLocalAddress();}
                if(nic.isUp()&&!nic.isLoopback()&&nic.supportsMulticast()&&privateAddress){
                    try{socket.joinGroup(new InetSocketAddress(group,PORT),nic);interfaces.add(nic);}catch(IOException ignored){ }
                }
            }
            if(interfaces.isEmpty())throw new IOException("No private multicast interface");
        } catch(Exception error){socket.close();throw error;}
        worker=Executors.newSingleThreadScheduledExecutor(r->{Thread t=new Thread(r,"Lumen skins announce");t.setDaemon(true);return t;});
        worker.scheduleWithFixedDelay(this::announce,0,10,TimeUnit.SECONDS);
        Thread receiver=new Thread(this::receive,"Lumen skins LAN");receiver.setDaemon(true);receiver.start();
    }
    private void announce(){
        if(!open||local==null||paused.getAsBoolean())return;
        try{
            byte[] data=encode(local);
            for(NetworkInterface nic:interfaces){socket.setNetworkInterface(nic);socket.send(new DatagramPacket(data,data.length,InetAddress.getByName(GROUP),PORT));}
        }catch(Exception ignored){ }
    }
    private void receive(){
        byte[] bytes=new byte[SkinData.MAX_PNG+25];
        // Global work bound (20 packets/s), plus one decode per source/second.
        Map<InetAddress,Long> sources=new LinkedHashMap<>();long second=0;int budget=0;
        while(open){
            try{
                DatagramPacket packet=new DatagramPacket(bytes,bytes.length);socket.receive(packet);
                InetAddress source=packet.getAddress();if(!(source instanceof Inet4Address)||!source.isSiteLocalAddress()||paused.getAsBoolean())continue;
                long now=System.nanoTime(),bucket=TimeUnit.NANOSECONDS.toSeconds(now);
                if(bucket!=second){second=bucket;budget=20;sources.clear();}
                if(budget--<=0||sources.put(source,now)!=null)continue;
                SkinData data=decode(bytes,packet.getLength());
                if(data.player.equals(self))continue;
                peers.entrySet().removeIf(e->now-e.getValue().receivedAt>TimeUnit.SECONDS.toNanos(45));
                if(peers.size()<MAX_PEERS||peers.containsKey(data.player))peers.put(data.player,data);
            }catch(SocketTimeoutException ignored){ }catch(Exception ignored){ }
        }
    }
    public SkinData get(UUID player){
        if(paused.getAsBoolean())return null;
        if(self.equals(player))return local;
        SkinData data=peers.get(player);
        if(data!=null&&System.nanoTime()-data.receivedAt>TimeUnit.SECONDS.toNanos(45)){peers.remove(player,data);return null;}
        return data;
    }
    @Override public void close(){open=false;socket.close();worker.shutdownNow();peers.clear();}
}
