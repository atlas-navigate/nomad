"""Cross-checks NOMAD's protobuf code against Meshtastic's official Python library (both directions)."""
import subprocess, sys, struct
from meshtastic.protobuf import mesh_pb2, portnums_pb2, telemetry_pb2, channel_pb2
ME, BOB = 0x0A0B0C0D, 0x11223344
def fr(m): b=m.SerializeToString(); return b'\x94\xc3'+struct.pack('>H',len(b))+b
def F(**k): return mesh_pb2.FromRadio(**k)
p=subprocess.Popen([sys.argv[1]],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
def rd():
    h=p.stdout.read(4); assert h[:2]==b'\x94\xc3',h; m=mesh_pb2.ToRadio(); m.ParseFromString(p.stdout.read(struct.unpack('>H',h[2:])[0])); return m
first=rd(); assert first.want_config_id
n=mesh_pb2.NodeInfo(num=BOB,snr=6.25,last_heard=1766300000,hops_away=2); n.user.long_name="Bob's Truck"; n.user.short_name='BOB'; n.position.latitude_i=int(38.95*1e7); n.position.longitude_i=int(-77.38*1e7); n.device_metrics.battery_level=81
ch=channel_pb2.Channel(index=0,role=1); ch.settings.name='LongFast'
def pkt(port,pay,to=ME,frm=BOB,id=77,req=0): m=mesh_pb2.MeshPacket(id=id,to=to,rx_time=1766300100,rx_snr=5,hop_limit=1,hop_start=3); setattr(m,'from',frm); m.decoded.portnum=port; m.decoded.payload=pay; m.decoded.request_id=req; return F(packet=m)
send=lambda x:(p.stdin.write(fr(x)),p.stdin.flush())
p.stdin.write(b'boot noise\x94\x94'); send(F(my_info=mesh_pb2.MyNodeInfo(my_node_num=ME))); send(F(node_info=n)); send(F(channel=ch)); send(F(config_complete_id=first.want_config_id))
send(pkt(portnums_pb2.TEXT_MESSAGE_APP,'Meet at the trailhead'.encode())); send(pkt(portnums_pb2.TEXT_MESSAGE_APP,b'Meet at the trailhead'))   # duplicate
t=rd(); m=t.packet; assert (m.to,m.want_ack,m.decoded.portnum,m.decoded.payload)==(BOB,True,1,b'On my way'),t
q=rd().packet; pos=mesh_pb2.Position(); pos.ParseFromString(q.decoded.payload); assert q.to==ME and q.decoded.portnum==3 and abs(pos.latitude_i/1e7-38.9)<1e-6 and abs(pos.longitude_i/1e7+77.4)<1e-6 and pos.altitude==-12 and pos.time==1766300200,pos
w=rd().packet; assert w.decoded.portnum==256 and w.decoded.payload==b'NM1\0x'
rt=mesh_pb2.Routing(error_reason=0); send(pkt(portnums_pb2.ROUTING_APP,rt.SerializeToString(),id=78,req=m.id)); p.stdin.close()
print(p.stdout.read().decode().strip()); assert p.wait()==0; print('Meshtastic protocol: matches the official library in both directions')
