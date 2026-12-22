"""Draws the NOMAD wiring schematic (SVG -> PDF, PNG)."""
import subprocess
W,H=1640,1130; o=[]
C=dict(pwr='#C8281E',bat='#D9730D',gnd='#22272E',gps='#1B7F4B',mesh='#1664B4',btn='#7A3FB0',i2c='#7A3FB0',rf='#8A6A00')
def T(x,y,s,size=15,c='#22272E',a='start',w=400): o.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{c}" text-anchor="{a}" font-weight="{w}">{s}</text>')
def box(x,y,w,h,ref,name,sub='',fill='#F7F9FB'):
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="{fill}" stroke="#22272E" stroke-width="2"/>'); T(x+14,y+26,ref,17,w=700); T(x+14+len(ref)*11+8,y+26,name,17,w=500)
    if sub: T(x+14,y+46,sub,13,'#5A6672')
def pin(x,y,side,num,label,c='#22272E'):                       # returns wire start
    d=22 if side=='r' else -22; o.append(f'<line x1="{x}" y1="{y}" x2="{x+d}" y2="{y}" stroke="#22272E" stroke-width="2"/><circle cx="{x}" cy="{y}" r="3" fill="#22272E"/>')
    T(x+(-10 if side=='r' else 10),y+5,label,14,a='end' if side=='r' else 'start'); T(x+d/2,y-5,num,11,'#5A6672','middle'); return (x+d,y)
def wire(pts,c,dot=[]):
    o.append(f'<polyline points="{" ".join(f"{x},{y}" for x,y in pts)}" fill="none" stroke="{C[c]}" stroke-width="2.6" stroke-linejoin="round"/>')
    for x,y in dot: o.append(f'<circle cx="{x}" cy="{y}" r="5" fill="{C[c]}"/>')
def gnd(x,y): o.append(f'<path d="M{x},{y} v12 M{x-12},{y+12} h24 M{x-8},{y+17} h16 M{x-3},{y+22} h6" stroke="#22272E" stroke-width="2.4" fill="none"/>')
def res(x,y,l,ref):  o.append(f'<rect x="{x}" y="{y-8}" width="{l}" height="16" fill="#fff" stroke="#22272E" stroke-width="2"/>'); T(x+l/2,y-14,ref,13,a='middle',w=600)
def btn(x,y,ref,lab): o.append(f'<path d="M{x},{y} h16 M{x+44},{y} h16 M{x+14},{y-12} h32 M{x+30},{y-12} v-10" stroke="#22272E" stroke-width="2.4" fill="none"/><circle cx="{x+16}" cy="{y}" r="3.5"/><circle cx="{x+44}" cy="{y}" r="3.5"/>'); T(x+30,y+24,ref,14,a='middle',w=700); T(x+30,y+41,lab,13,'#5A6672','middle')
T(40,48,'NOMAD wiring schematic',28,w=700); T(40,74,'Mesh phone, revision D. Net names match firmware/src/pins.h. P1 pin numbers are from the board maker\'s schematic. Pin 1 is at the end marked 5V and 3V3.',15,'#5A6672')
# screen board
X,Y=560,130; box(X,Y,460,780,'U1','Waveshare ESP32-P4-WIFI6','Touch-LCD-4.3: 4.3 in 480x800, ETA6098 charger')
T(X+230,Y+90,'P1  40-pin header (socket removed, wires on its pads)',13,'#5A6672','middle',600)
L={}; R={}
for i,(n,l) in enumerate([('18','3V3'),('19','GND'),('22','GPIO30  GPS_RX'),('20','GPIO29  GPS_TX')]): R[n]=pin(X+460,Y+120+i*35,'r',n,l)
for i,(n,l) in enumerate([('2','3V3'),('5','GND'),('4','GPIO7  SDA'),('6','GPIO8  SCL')]): R[n]=pin(X+460,Y+365+i*35,'r',n,l)
for i,(n,l) in enumerate([('31','GPIO32  MESH_RX'),('16','GPIO28  MESH_TX'),('13','GND')]): L[n]=pin(X,Y+120+i*40,'l',n,l)
T(X+230,Y+490,'On-board plugs',14,'#5A6672','middle',600)
L['cn1']=pin(X,Y+500,'l','1','BAT +'); L['cn2']=pin(X,Y+540,'l','2','BAT -')
for i,s_ in enumerate(['USB-C marked USB TO UART: charge and program','POWER button: on, or hold 2 s for off','BOOT button (GPIO35): Action. Don\'t hold it while switching on','microSD: NOMAD card, 4-bit SDMMC','Already wired on the board: touch, Wi-Fi. Leave SPK empty','Battery level: GPIO20, on the board']): T(X+24,Y+620+i*24,s_,13,'#5A6672')
# GPS
gx,gy=1250,170; box(gx,gy,300,205,'U3','DAN-F10N board','GNSS.store ELT0469, 6-pin JST SH')
G={k:pin(gx,gy+80+i*35,'l','',k) for i,k in enumerate(['VCC  (3.3 V)','GND','TX','RX'])}
gk=list(G.values()); wire([R['18'],gk[0]],'pwr'); wire([R['19'],gk[1]],'gnd'); wire([R['22'],gk[2]],'gps'); wire([R['20'],gk[3]],'gps')
T(gx,gy+225,'Pin order is on the seller\'s datasheet (free login).',13,'#C8281E'); T(gx,gy+243,'Check it before you connect. The other 2 pins stay open.',13,'#C8281E')
# compass
mx,my=1250,430; box(mx,my,300,190,'U4','LSM303AGR','Adafruit 4413, tilt-corrected compass')
Q=[pin(mx,my+65+i*35,'l','',k) for i,k in enumerate(['VIN','GND','SDA','SCL'])]
for k,(n,c) in enumerate([('2','pwr'),('5','gnd'),('4','i2c'),('6','i2c')]): wire([R[n],Q[k]],c)
# Heltec
rx,ry=110,170; box(rx,ry,300,300,'U2','Heltec WiFi LoRa 32 V4','Stock Meshtastic, US915, set to 22 dBm')
K={}
for i,(k,l) in enumerate([('TX1','J2-6  TX (GPIO43)'),('RX1','J2-5  RX (GPIO44)'),('GND','J2-1  GND')]): K[k]=pin(rx+300,ry+80+i*40,'r',{'TX1':'6','RX1':'5','GND':'1'}[k],l)
K['V+']=pin(rx+300,ry+230,'r','+','BAT +  (SH1.25)'); K['V-']=pin(rx+300,ry+265,'r','-','BAT -')
wire([K['TX1'],L['31']],'mesh'); res(460,K['TX1'][1],50,'R1 4.7k'); wire([K['RX1'],L['16']],'mesh'); wire([K['GND'],L['13']],'gnd')
o.append(f'<path d="M{rx},{ry+80} h-40 v-60" stroke="{C["rf"]}" stroke-width="3" fill="none"/><path d="M{rx-40},{ry+22} v-34 M{rx-56},{ry-22} L{rx-40},{ry+4} L{rx-24},{ry-22}" stroke="{C["rf"]}" stroke-width="3" fill="none"/>'); T(rx+10,ry+85,'LoRa IPEX',14); T(24,ry+110,'ANT1',14,w=700); T(24,ry+127,'915 MHz',12,'#5A6672'); T(24,ry+142,'via SMA',12,'#5A6672'); T(24,ry+157,'pigtail',12,'#5A6672')
# battery
bx,by=110,690; box(bx,by,300,150,'BT1','LiPo 606090','3.7 V 4000 mAh, built-in protection')
Bp=pin(bx+300,by+80,'r','','+  red'); Bm=pin(bx+300,by+120,'r','','-  black')
cp,cm=L['cn1'],L['cn2']; wire([Bp,(470,Bp[1]),(470,cp[1]),cp],'bat',[(470,cp[1])]); wire([Bm,(500,Bm[1]),(500,cm[1]),cm],'gnd',[(500,cm[1])])
sy=560; wire([(470,cp[1]),(470,sy+14)],'bat'); o.append(f'<circle cx="470" cy="{sy+14}" r="4" fill="#fff" stroke="#22272E" stroke-width="2"/><circle cx="470" cy="{sy-30}" r="4" fill="#fff" stroke="#22272E" stroke-width="2"/><line x1="470" y1="{sy+10}" x2="452" y2="{sy-26}" stroke="#22272E" stroke-width="2.6"/>')
T(300,sy-6,'S1  slide switch',14,w=700); T(300,sy+12,'mesh radio on / off',13,'#5A6672'); wire([(470,sy-34),(470,K['V+'][1]),K['V+']],'bat'); wire([(500,cm[1]),(500,K['V-'][1]),K['V-']],'gnd')
# notes
o.append(f'<rect x="40" y="940" width="{W-80}" height="160" rx="6" fill="#FFF7E8" stroke="#D9730D" stroke-width="1.5"/>'); T(60,968,'Before you connect the battery',17,w=700)
N=['Check + and - at both BAT plugs with a meter. Plugs from different sellers are often wired in reverse, and a reversed cell can overheat.','Charge only through U1\'s USB-C. Never plug in the Heltec\'s own USB-C with the battery connected: that would put two chargers on one cell.',"U1's drawing sets charging to roughly 0.2 A, but one misprinted digit would make it 2 A. Use a cell rated for 2 A charging, and measure it. The charger can't sense cell temperature.",'S1 carries only the radio and is rated for 0.5 A. Keep the Heltec at 22 dBm (about 0.4 A), since full power can take 0.75 A. Screw ANT1 on before the radio is powered.','R1 keeps the radio from feeding the screen board while that is off. For the reverse, NOMAD\'s code lets go of GPIO28 while the radio is off. Use 24 AWG for battery, 28 AWG for signals.']
for i,s in enumerate(N): T(60,994+i*21,f'{i+1}.  {s}',14)
svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" font-family="Inter,Arial,sans-serif"><rect width="{W}" height="{H}" fill="#fff"/>{"".join(o)}</svg>'
open('NOMAD_schematic.svg','w').write(svg); subprocess.run(['rsvg-convert','-f','pdf','-o','NOMAD_schematic.pdf','NOMAD_schematic.svg'],check=True); subprocess.run(['rsvg-convert','-w','1640','-o','NOMAD_schematic.png','NOMAD_schematic.svg'],check=True)
