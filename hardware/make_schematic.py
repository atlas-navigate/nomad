"""Draws the NOMAD wiring sheets: 1 schematic, 2 wire positions on the real boards, 3 wire list and polarity checks.
Every sheet reads the same WIRES list. Writes SVG and PNG per sheet, and one PDF. Needs: pip install cairosvg pypdf."""
import cairosvg, io
from html import escape
from pypdf import PdfWriter, PdfReader
REV='U'; W,H=2400,1700
INK='#22272E'; DIM='#5A6672'; WARN='#C8281E'
COL=dict(red='#D42A20',black='#1E2227',green='#1E9A53',yellow='#E3AE00',blue='#1F63C7',white='#FFFFFF',gray='#8B9199')
# The 40-pin header, from the screen board maker's drawing and the names printed on the board
P1={1:'5V',2:'3V3',3:'5V',4:'SDA',5:'GND',6:'SCL',7:'37',8:'2',9:'38',10:'GND',11:'5',12:'3',13:'GND',14:'4',15:'21',16:'28',17:'22',18:'3V3',19:'GND',20:'29',21:'24',22:'30',23:'25',24:'31',25:'DM',26:'GND',27:'DP',28:'34',29:'GND',30:'35',31:'32',32:'49',33:'GND',34:'50',35:'46',36:'51',37:'47',38:'52',39:'48',40:'GND'}
# number: (colour, AWG, from, to, what it carries)
WIRES={1:('green',28,'U1 P1 pin 31 (32)','U2 J2 pin 6 (43, TX)','Radio to screen board, through R1'),
2:('yellow',28,'U1 P1 pin 16 (28)','U2 J2 pin 5 (44, RX)','Screen board to radio'),
3:('black',28,'U1 P1 pin 13 (GND)','U2 J2 pin 1 (GND)','Ground'),
4:('red',28,'U1 P1 pin 18 (3V3)','U3 3V3','GPS power, 3.3 V'),
5:('black',28,'U1 P1 pin 19 (GND)','U3 GND','Ground'),
6:('green',28,'U1 P1 pin 20 (29)','U3 RX','Screen board to GPS'),
7:('white',28,'U1 P1 pin 22 (30)','U3 TX','GPS to screen board'),
8:('red',28,'U1 P1 pin 2 (3V3)','U4 VIN','Motion sensor power, 3.3 V'),
9:('black',28,'U1 P1 pin 5 (GND)','U4 GND','Ground'),
10:('blue',28,'U1 P1 pin 4 (SDA)','U4 SDA','Data'),
11:('yellow',28,'U1 P1 pin 6 (SCL)','U4 SCL','Clock'),
12:('red',24,'X1 +','Splice A','Battery +, through TH1'),
13:('red',24,'Splice A','U1 BAT, contact marked +','Battery + to the phone'),
14:('red',24,'Splice A','S1 middle pin','Battery + to the switch'),
15:('red',24,'S1 top pin','U2 Bat, contact marked +','Switched battery + to the radio'),
16:('black',24,'X1 \u2212','Splice B','Battery \u2212'),
17:('black',24,'Splice B','U1 BAT, contact marked \u2212','Battery \u2212 to the phone'),
18:('black',24,'Splice B','U2 Bat, contact marked \u2212','Battery \u2212 to the radio'),
19:('gray','coax','U2 gold socket marked 915','ANT1 jack in the case','Mesh antenna lead')}
o=[]
def T(x,y,s,size=19,c=INK,a='start',w=400,rot=None):
    r=f' transform="rotate({rot} {x} {y})"' if rot else ''
    o.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{c}" text-anchor="{a}" font-weight="{w}"{r}>{escape(s)}</text>')
def R(x,y,w,h,fill='#F7F9FB',st=INK,sw=2,rx=6,dash=''): o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{st}" stroke-width="{sw}"'+(f' stroke-dasharray="{dash}"' if dash else '')+'/>')
def C(x,y,r,fill='#fff',st=INK,sw=2): o.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{fill}" stroke="{st}" stroke-width="{sw}"/>')
def P(pts,c,sw,cap='round'): o.append(f'<polyline points="{" ".join(f"{x},{y}" for x,y in pts)}" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linejoin="round" stroke-linecap="{cap}"/>')
def wire(n,pts,tags=()):
    c=COL[WIRES[n][0]]; t=5 if WIRES[n][1]==24 else 3.6
    P(pts,'#fff',t+7,'butt')
    if c=='#FFFFFF': P(pts,'#4B535C',t+2.4); P(pts,c,t-.6)
    else: P(pts,c,t+.6)
    for x,y in tags: TAGS.append((n,x,y))
TAGS=[]
def tags():
    for n,x,y in TAGS:
        c=COL[WIRES[n][0]]; C(x,y,12.5,'#fff',c if c!='#FFFFFF' else '#4B535C',3); T(x,y+6,str(n),16,a='middle',w=700)
    TAGS.clear()
def X(x,y,r=6,c=WARN): o.append(f'<path d="M{x-r},{y-r} L{x+r},{y+r} M{x-r},{y+r} L{x+r},{y-r}" stroke="{c}" stroke-width="2.6"/>')
def plus(x,y,s=9): o.append(f'<path d="M{x-s},{y} h{2*s} M{x},{y-s} v{2*s}" stroke="{COL["red"]}" stroke-width="4.5"/>')
def minus(x,y,s=9): o.append(f'<path d="M{x-s},{y} h{2*s}" stroke="{COL["black"]}" stroke-width="4.5"/>')
def head(n,title,sub):
    T(50,56,title,34,w=700); T(50,90,sub,19,DIM); T(W-50,50,f'NOMAD wiring, revision {REV}, sheet {n} of 3',20,a='end',w=700); T(W-50,78,'Not built or tested. Have someone qualified check it before use.',18,WARN,'end',600)
def ant(x,y,c='#8A6A00'): o.append(f'<path d="M{x},{y} v-46 M{x-18},{y-46} L{x},{y-20} L{x+18},{y-46}" stroke="{c}" stroke-width="3.4" fill="none"/>')
def save(name):
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" font-family="Inter,Arial,sans-serif"><rect width="{W}" height="{H}" fill="#fff"/>{"".join(o)}</svg>'
    open(name+'.svg','w').write(svg); cairosvg.svg2png(bytestring=svg.encode(),write_to=name+'.png',output_width=W); o.clear()
    return cairosvg.svg2pdf(bytestring=svg.encode())

# ---------------------------------------------------------------- sheet 1: schematic
head(1,'Schematic','Numbers in circles are wire numbers: the same ones are on sheets 2 and 3. A red cross means: leave it empty. Pin orders are drawn as they are on the boards.')
def box(x,y,w,h,ref,name,sub=()):
    R(x,y,w,h); T(x+18,y+32,ref,23,w=700); T(x+18+len(ref)*14+12,y+32,name,21,w=600)
    for i,s in enumerate(sub): T(x+18,y+58+i*23,s,17,DIM)
def pin(x,y,side,num,label,used=True):
    d=30 if side=='r' else -30; P([(x,y),(x+d,y)],INK if used else '#A8B0B8',2.4); T(x+(-12 if side=='r' else 12),y+6,label,19,INK if used else DIM,'end' if side=='r' else 'start',500 if used else 400)
    if num: T(x+d/2,y-7,num,16,DIM,'middle')
    if not used: X(x+d,y)
    return (x+d,y)
# U1
ux,uw=960,540; box(ux,140,uw,1060,'U1','Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3',['Screen, main processor and battery charger'])
T(ux+uw/2,236,'P1, the 40-pin header: solder to its pads',18,DIM,'middle',600)
A={31:pin(ux,280,'l','31','32  (radio in)'),16:pin(ux,330,'l','16','28  (radio out)'),13:pin(ux,530,'l','13','GND')}
for n,l,y in((22,'30  (GPS in)',330),(20,'29  (GPS out)',380),(18,'3V3',430),(19,'GND',530),(2,'3V3',760),(5,'GND',860),(6,'SCL',910),(4,'SDA',960)): A[n]=pin(ux+uw,y,'r',str(n),l)
T(ux+20,610,'Pins 1 and 3 of P1 carry 5 V, right beside pin 2.',17,WARN,w=600); T(ux+20,634,'Nothing in this phone may touch them.',17,WARN,w=600)
A['b+']=pin(ux,1070,'l','1','BAT, marked +'); A['b-']=pin(ux,1130,'l','2','BAT, marked \u2212')
T(ux+20,1040,'BAT socket, MX1.25',17,DIM,w=600)
for i,s in enumerate(['RTC socket: leave empty, it looks like BAT','SPK socket: leave empty','USB TO UART: charging and loading firmware']): T(ux+20,694+i*25,s,17,DIM)
T(ux+uw-20,1172,'The maker calls P1 "J3" and BAT "J2" on its own drawing.',15,DIM,'end')
# U2
hx,hw=110,440; box(hx,140,hw,700,'U2','Heltec WiFi LoRa 32 V4',['Mesh radio, 22 dBm at most'])
T(hx+hw-12,236,'J2, the row with RST beside it',17,DIM,'end',600)
B={6:pin(hx+hw,280,'r','6','43  (TX)'),5:pin(hx+hw,330,'r','5','44  (RX)')}
for n,l,y in((4,'Ve',380),(3,'Ve',430),(2,'5V',480)): pin(hx+hw,y,'r',str(n),l,False)
B[1]=pin(hx+hw,530,'r','1','GND')
T(hx+18,330,'J2 pins 7 to 18: empty',17,DIM); T(hx+18,355,'J3, the other row: empty',17,DIM)
T(hx+hw-12,614,'Bat socket, SH1.25 (JP2)',17,DIM,'end',600)
B['-']=pin(hx+hw,650,'r','2','marked \u2212'); B['+']=pin(hx+hw,710,'r','1','marked +'); pin(hx+hw,780,'r','','Sol socket (JP3)',False)
# antenna 1
P([(hx,450),(hx-45,450),(hx-45,420)],'#8A6A00',3.4); ant(hx-45,420); T(hx+14,456,'gold socket marked 915',17); T(hx-60,484,'ANT1',18,w=700); T(hx-72,506,'915 MHz',15,DIM)
C(hx-22,450,12.5,'#fff',COL['gray'],3); T(hx-22,456,'19',16,a='middle',w=700)
wire(1,[B[6],A[31]],[(650,280),(890,280)]); R(715,266,100,28,'#fff'); T(765,287,'4.7k',18,a='middle',w=600); T(765,256,'R1',19,a='middle',w=700)
wire(2,[B[5],A[16]],[(650,330)]); wire(3,[B[1],A[13]],[(650,530)])
# U3
gx,gw=1800,440; box(gx,140,gw,560,'U3','SparkFun NEO-F10N, GPS-24114')
T(gx+18,236,'Row marked External Serial',17,DIM,w=600)
pin(gx,280,'l','','no name',False); g={k:pin(gx,y,'l','',l) for k,l,y in(('TX','TX',330),('RX','RX',380),('3','3V3',430),('G','GND',530))}; pin(gx,480,'l','','no name',False)
T(gx+18,574,'Cut the links USB-TX and USB-RX on its back',17,WARN,w=600)
for i,s in enumerate(['5V hole, on the other row: never use it','Its USB socket and the other row: empty']):
    T(gx+18,602+i*25,s,17,DIM)
P([(gx+gw,330),(gx+gw+45,330),(gx+gw+45,300)],'#8A6A00',3.4); ant(gx+gw+45,300); T(gx+gw-12,336,'SMA',19,a='end'); T(gx+gw+45,358,'ANT2',18,a='middle',w=700); T(gx+gw+45,380,'Waveshare',15,DIM,'middle'); T(gx+gw+45,398,'Q23',15,DIM,'middle')
wire(7,[A[22],g['TX']],[(1650,330)]); wire(6,[A[20],g['RX']],[(1650,380)]); wire(4,[A[18],g['3']],[(1650,430)]); wire(5,[A[19],g['G']],[(1650,530)])
box(gx,740,gw,400,'U4','Adafruit 4413, LSM303AGR',)
T(gx+18,1052,'Accelerometer and compass.',17,DIM); T(gx+18,1077,'Its other holes and two plugs: empty',17,DIM)
s={k:pin(gx,y,'l','',l) for k,l,y in(('V','VIN',800),('G','GND',900),('C','SCL',950),('D','SDA',1000))}; pin(gx,850,'l','','3V',False);  T(gx+130,806,'(holes from the VIN end)',16,DIM)
pin(gx,1110,'l','','INTM',False)
for n,k,lx in((2,'V',1600),(5,'G',1630),(6,'C',1660),(4,'D',1690)): wire({2:8,5:9,6:11,4:10}[n],[A[n],(lx,A[n][1]),(lx,s[k][1]),s[k]],[(1735,s[k][1])])
# battery and switch
box(70,1010,360,190,'BT1','MakerFocus battery',['10,000 mAh, 3.7 V, 1 cell']); T(88,1106,'Protection',17,DIM); T(88,1128,'board inside',17,DIM)
b1=pin(430,1100,'r','','red, should be +'); b2=pin(430,1160,'r','','black, should be \u2212')
R(460,1072,64,116,'#fff'); C(480,1100,5); C(480,1160,5); T(492,1062,'X1',18,a='middle',w=700); T(492,1206,'PH2.0 plug',15,DIM,'middle'); plus(505,1100,7); minus(505,1160,7)
wire(12,[(524,1100),(800,1100),(800,1070)],[(745,1100)]); 
R(560,1078,130,44,'#fff'); P([(575,1100),(600,1100),(648,1100)],INK,3); P([(648,1100),(675,1100)],INK,3); C(600,1100,4); C(648,1100,4); T(560,1066,'TH1',18,w=700); T(604,1066,'45 \u00b0C cut-out',17,DIM); T(560,1144,'normally closed',15,DIM)
wire(13,[(800,1070),A['b+']],[(895,1070)]); wire(16,[(524,1160),(870,1160),(870,1130)],[(620,1160)]); wire(17,[(870,1130),A['b-']],[(912,1130)])
wire(18,[(870,1130),(870,650),B['-']],[(870,760)])
R(610,790,130,190,'#fff'); T(596,850,'S1',22,a='end',w=700); T(596,875,'mesh',16,DIM,'end'); T(596,895,'switch',16,DIM,'end')
S1={k:(770,y) for k,y in(('t',825),('m',885),('b',945))}
for k,l in(('t','top'),('m','middle'),('b','bottom')): P([(715,S1[k][1]),(770,S1[k][1])],INK,2.4); C(715,S1[k][1],5); T(755,S1[k][1]-7,l[0].upper() if 0 else '',14)
P([(715,885),(690,870),(706,828)],INK,3.4); T(622,830,'top',16,DIM); T(622,891,'middle',16,DIM); T(622,951,'bottom',16,DIM)
X(770,945); T(770,970,'empty',16,WARN,'middle')
wire(14,[(800,1070),(800,885),S1['m']],[(800,985)]); wire(15,[S1['t'],(800,825),(800,710),B['+']],[(690,710)])
C(800,1070,8,COL['red'],COL['red']); T(812,1056,'A',20,w=700); C(870,1130,8,COL['black'],COL['black']); T(884,1164,'B',20,w=700)
T(596,925,'drawn on',16,DIM,'end'); T(596,945,'(lever up)',16,DIM,'end')
tags()
# notes
R(50,1240,W-100,420,'#FFF7E8','#D9730D'); T(74,1278,'Read this before you connect anything',23,w=700)
N=[('S1 has three pins.','Battery + goes to the middle pin. The top pin feeds the radio. The bottom pin stays empty. Lever up is on. It carries the radio only, and is rated 0.5 A.'),
('Go by the marks + and \u2212 on the boards, not by wire colors.','Ready-made leads are often wired the other way round. Sheet 3 has a check for each plug.'),
('BAT on U1 has no protection against a reversed battery on its maker\'s drawing.','A plug put in the wrong way round can destroy the board or overheat the cell.'),
('U2 has a protection transistor in its Bat \u2212 line.','So that contact does not beep to GND on a meter. That is normal. Don\'t count on it to save a reversed battery.'),
('Charge only through U1\'s socket marked USB TO UART.','Never plug in the Heltec\'s own USB while the battery is connected: two chargers would then share one cell.'),
('TH1 goes in the + wire before splice A,','so it cuts off the phone, the radio and charging. Tape it flat on the cell. Use one rated for at least 3 A.'),
('Charging current:','U1\'s drawing works out to about 0.2 A, but one misprinted digit would make it 2 A. Measure it. BT1 is listed for 2 A charging.'),
('R1 sits in wire 1','and keeps the radio from feeding U1 while the phone is off. Fit it close to P1 and cover it with heat-shrink.'),
('Connect and disconnect U3 and U4 only with the power off.','Screw ANT1 on before the radio gets power, and never swap ANT1 and ANT2.'),
('Wire:','24 AWG silicone for wires 12 to 18, 28 AWG for wires 1 to 11. Leave about 80 mm spare on each. Twist 13 with 17, and 15 with 18.')]
for i,(b,t) in enumerate(N): o.append(f'<text x="74" y="{1314+i*34}" font-size="19" fill="{INK}"><tspan font-weight="700">{i+1}.  {escape(b)}</tspan> {escape(t)}</text>')
pdf=[save('NOMAD_schematic')]

# ---------------------------------------------------------------- sheet 2: positions on the real boards
head(2,'Where each wire goes on the real boards','The phone opened like a book. Boards and holes are drawn in their true order and spacing. Plugs, battery and spare wire are not to scale.')
yl=lambda z: round(275+(127-z)*10,1); yz=lambda z: round(185+(127-z)*10,1); xl=lambda x: round(60+(33.4-x)*10,1); xr=lambda x: round(1330+(x+37.4)*10,1)
# U1 from the back
T(60,136,'U1  screen board, seen from its back',23,w=700); T(60,163,'USB sockets at the bottom',18,DIM)
R(xl(33.4),yl(125.3),668,1144,'#ECEFF2','#9AA3AC',2,26); R(xl(30),yl(118.4),600,1025,'#DCE8F5','#2F5D92',2.4,8)
def part(x0,y0,w,h,t,sub='',f='#fff',c=DIM): R(x0,y0,w,h,f,'#7B8793',1.8,5); T(x0+w/2,y0+h/2+6-(10 if sub else 0),t,17,c,'middle',600); (T(x0+w/2,y0+h/2+18,sub,15,c,'middle') if sub else 0)
part(140,485,130,120,'Wi-Fi'); part(300,645,190,200,'ESP32-P4','processor'); part(110,805,110,150,'microSD'); None
part(xl(17),1371,96,56,'USB TO','UART','#fff',INK); part(xl(-7.6),1371,96,56,'USB','taped over')
part(90,1185,56,66,'SPK'); X(118,1235,8)
rt=(700,yl(105.6)-23); part(672,yl(108)-22,62,46,'RTC','','#fff'); T(745,yl(108)-6,'RTC: never plug',16,WARN,w=600); T(745,yl(108)+14,'the battery in here',16,WARN,w=600)
used={2:8,4:10,6:11,5:9,13:3,16:2,18:4,19:5,20:6,22:7,31:1}
T(660,yl(97.4)-26,'even pins',15,DIM,'middle'); T(724,yl(97.4)-26,'odd',15,DIM,'middle')
T(560,yl(97.4)-26,'P1',20,w=700)
def pad(n):
    z=97.4-((n-1)//2)*2.54; return (660 if n%2==0 else 724, yl(z))
def padw(n):
    x,y=pad(n); return [(x,y),(x+30,y),(x+38,y+12.7)] if n%2==0 else [(x,y)]
lane=[(1,31,990,1080,2110,848),(2,16,1015,1060,2085,874),(3,13,1040,1040,2060,975)]
for w,p,lx,yb,rx,ty in lane:
    q=padw(p); ye=q[-1][1]; wire(w,q+[(lx,ye),(lx,yb),(rx,yb),(rx,yz({1:65.16,2:62.62,3:52.46}[w])),(xr(31.93),yz({1:65.16,2:62.62,3:52.46}[w]))],[(905 if p%2 else 940,ye),(rx,{1:925,2:965,3:1005}[w])])
for w,p,lx,z in((7,22,1070,103.33),(6,20,1095,100.79),(4,18,1120,98.25),(5,19,1145,93.17)):
    q=padw(p); ye=q[-1][1]; wire(w,q+[(lx,ye),(lx,yz(z)),(xr(-29.88),yz(z))],[(905 if p%2 else 940,ye),(1352 if w in(6,5) else 1318,yz(z))])
for w,p,lx,z in((10,4,1180,56.69),(11,6,1205,59.23),(9,5,1230,61.77),(8,2,1255,66.85)):
    q=padw(p); ye=q[-1][1]; t=yz(z); mid=[(lx,814),(1500,814),(1500,t)] if w==8 else [(lx,t)]
    wire(w,q+[(lx,ye)]+mid+[(xr(-16.35),t)],[(905 if p%2 else 940,ye),({8:1310,9:1345,11:1310,10:1345}[w],mid[0][1])])
for n in P1:
    x,y=pad(n); u=used.get(n); c=COL[WIRES[u][0]] if u else '#C9CFD5'
    R(x-13,y-6,26,12,c,INK if u else '#8B9199',1.6,2)
    hot=P1[n]=='5V'
    s=f'{n}  {P1[n]}' if n%2 else f'{P1[n]}  {n}'
    if n%2 and u: R(x+16,y-9,72,18,'#fff','#fff',0,2)
    T(x+(20 if n%2 else -20),y+6,s,16.5,WARN if hot else INK if u else '#7B8793','start' if n%2 else 'end',700 if u or hot else 400)
T(815,yl(97.4)-1,'5 V: never touch',15,WARN,w=600)
# tray from the front
T(1640,136,'Boards on the tray, seen from the front',23,w=700); T(1640,163,'Parts toward you',18,DIM)
# U3
R(xr(-31.15),yz(128.7),381,508,'#FBE9E7','#B23A2E',2.4,6); R(xr(-12.1)-32,yz(134),64,75,'#E7D9A8','#8A6A00',2,4); T(xr(-31),yz(131.5),'ANT2 goes here',17,DIM)
T(1560,240,'U3  GPS board',21,w=700); T(1560,266,'row marked External Serial',16,DIM); T(1560,288,'at your left',16,DIM); part(1520,355,160,122,'NEO-F10N'); part(1555,610,90,70,'USB','empty')
for z,l,u in((105.87,'no name',0),(103.33,'TX',7),(100.79,'RX',6),(98.25,'3V3',4),(95.71,'no name',0),(93.17,'GND',5)):
    C(xr(-29.88),yz(z),8,COL[WIRES[u][0]] if u else '#fff',INK,2); T(xr(-29.88)+16,yz(z)+6,l,16.5,INK if u else '#7B8793',w=700 if u else 400)
for i,l in enumerate(['RST','EVT','PPS','SAFE','RX','TX','5V','3V3','GND']): y=yz(93.17+(8-i)*2.54); C(xr(5.68),y,7,'#fff','#8B9199',1.6); T(xr(5.68)-14,y+5,l,14,WARN if l=='5V' else '#7B8793','end')
T(xr(6.95)+12,yz(105),'other row:',16,DIM); T(xr(6.95)+12,yz(103),'leave empty',16,DIM); T(1420,630,'Cut the links',15,WARN,w=600); T(1420,649,'USB-TX, USB-RX',15,WARN,w=600); T(1420,668,'on the back',15,WARN,w=600)
# U4
R(xr(-18.89),yz(73.2),178,254,'#E9ECEF','#3A4149',2.4,20); T(1640,805,'U4',21,a='middle',w=700); T(1650,829,'compass',16,DIM,'middle')
for z,l,u in((66.85,'VIN',8),(64.31,'3V',0),(61.77,'GND',9),(59.23,'SCL',11),(56.69,'SDA',10),(54.15,'INTM',0)):
    C(xr(-16.35),yz(z),8,COL[WIRES[u][0]] if u else '#fff',INK,2); T(xr(-16.35)+15,yz(z)+6,l,16.5,INK if u else '#7B8793',w=700 if u else 400)
# U2
R(xr(7.8),yz(97),254,490,'#E6E8EA','#3A4149',2.4,6); R(xr(12),yz(87),122,250,'#20262C','#20262C',1,6); T(xr(20.5),yz(92),'U2  mesh radio',20,a='middle',w=700); T(xr(18.1),yz(75),'its screen',16,'#C9CFD5','middle')
C(xr(20.5),yz(99),11,'#E7D9A8','#8A6A00',3); 
wire(19,[(xr(20.5),yz(99)),(xr(20.5),yz(103)),(2150,yz(103)),(2150,yz(127))],[(2150,345)]); T(2170,yz(124),'to the ANT1 jack',17,DIM); T(2170,yz(122),'in the case',17,DIM); T(xr(20.5)-18,yz(99.6),'marked 915',15,DIM,'end')
R(xr(20.5)-45,yz(50.5),90,38,'#D5D9DD','#7B8793',1.8,5); T(xr(20.5)+22,yz(47.9),'USB',14,DIM,'middle',600)
J2=['GND','5V','Ve','Ve','44','43','RST','0','36','35','34','33','47','48','26','21','20','19']
for i,l in enumerate(J2):
    y=yz(52.46+2.54*i); u={0:3,4:2,5:1}.get(i); C(xr(31.93),y,8,COL[WIRES[u][0]] if u else '#fff',INK if u else '#8B9199',2 if u else 1.6); 
    if i<7: T(xr(31.93)-13,y+5,l+{4:' RX',5:' TX'}.get(i,''),15,WARN if l=='5V' else INK if u else '#7B8793','end',700 if u else 400)
    C(xr(9.07),y,6,'#fff','#8B9199',1.4)
T(2138,yz(66.5),'J2, the row with',16,DIM); T(2138,yz(64.5),'the RST button:',16,DIM); T(2138,yz(62.5),'pin 1 (GND) at',16,DIM); T(2138,yz(60.5),'the USB end',16,DIM); T(2138,yz(57),'J3, the other',16,DIM); T(2138,yz(55),'row: empty',16,DIM)
# S1
R(1318,yz(73.9),35,86,'#D9DDE1',INK,2,3); R(1290,yz(73.4),28,22,'#4F545A','#4F545A',1,3); T(1318,688,'S1',21,a='middle',w=700)
for z in(72.1,69.6,67.1): R(1353,yz(z)-4,60,8,'#C8A24A',INK,1.4,1)
X(1420,yz(67.1),7); 
# harness
A_=(1435,1230); B_=(1390,1270)
wire(17,[(765,1130),(820,1130),(820,1270),B_],[(870,1270)]); wire(13,[(765,1100),(850,1100),(850,1230),A_],[(910,1230)])
wire(18,[B_,(1390,1110),(1849,1110),(1849,966)],[(1600,1110)]); wire(14,[A_,(1435,yz(69.6)),(1413,yz(69.6))],[(1435,1180)]); wire(15,[(1413,yz(72.1)),(1462,yz(72.1)),(1462,1138),(1879,1138),(1879,966)],[(1700,1138)])
wire(16,[(1150,1500),(1390,1500),B_],[(1390,1390)]); wire(12,[(1150,1560),(1435,1560),A_],[(1435,1390)])
R(1190,1538,130,44,'#fff'); T(1255,1566,'TH1  45 \u00b0C',18,a='middle',w=700); T(1255,1604,'taped flat on the cell',15,DIM,'middle')
C(*A_,9,COL['red'],COL['red']); T(1449,1222,'A',20,w=700); C(*B_,9,COL['black'],COL['black']); T(1366,1296,'B',20,w=700)
R(760,1450,240,190,'#E9ECEF',INK,2.4,8); T(778,1484,'BT1  battery',21,w=700); T(778,1510,'It lies behind the tray.',16,DIM); T(778,1532,'Connect it last.',16,WARN,w=600)
P([(1000,1500),(1060,1500)],COL['black'],6); P([(1000,1560),(1060,1560)],COL['red'],6); R(1060,1476,42,108,'#fff'); R(1102,1476,48,108,'#F1F3F5'); minus(1126,1500,8); plus(1126,1560,8); T(1104,1462,'X1  PH2.0',18,a='middle',w=700)
# sockets on U1 and U2
R(735,1081,36,68,'#F4EFE2',INK,2,3); T(728,1106,'+',22,COL['red'],'end',700); T(728,1136,'\u2212',22,INK,'end',700); T(690,1121,'BAT',20,a='end',w=700)
R(1833,yz(53.2),62,50,'#F4EFE2',INK,2,3,'6 4'); T(1849,955,'\u2212',20,INK,'middle',700); T(1879,955,'+',20,COL['red'],'middle',700); T(1770,957,'Bat, on',15,DIM,'end'); T(1770,975,'the back',15,DIM,'end')
P([(1775,957),(1830,957)],DIM,1.4)
tags()
# R1 on wire 1
R(1040,1067,96,26,'#fff'); T(1088,1087,'R1 4.7k',17,a='middle',w=700)
# close-ups
def inset(x,w,t,sub): R(x,1190,w,460,'#FBFCFD','#9AA3AC',2,8); T(x+16,1222,t,20,w=700); T(x+16,1246,sub,15,DIM)
inset(1500,270,'BAT on U1','from the back, USB end down')
R(1560,1300,80,170,'#F4EFE2',INK,2.4,4); P([(1640,1350),(1740,1350)],COL['red'],7); P([(1640,1420),(1740,1420)],COL['black'],7); plus(1540,1350); minus(1540,1420)
T(1516,1290,'the header is up here',15,DIM); T(1516,1500,'the USB end is down here',15,DIM); T(1516,1546,'Both marks are printed on',16); T(1516,1568,'the board. + is the contact',16); T(1516,1590,'nearer the 40-pin header.',16); T(1516,1626,'Plug: MX1.25',15,DIM)
inset(1785,280,'Bat on U2','from the back, USB end down')
R(1805,1280,240,130,'#3A4149','#3A4149',1,4); R(1822,1330,84,70,'#F4EFE2',INK,2,4); R(1944,1330,84,70,'#F4EFE2',INK,2,4); R(1910,1385,30,34,'#C9CFD5',INK,1.5,3)
T(1864,1306,'Sol',17,'#fff','middle',600); T(1986,1306,'Bat',17,'#fff','middle',700); X(1864,1366,13)
P([(1970,1400),(1970,1450)],COL['red'],6); P([(2002,1400),(2002,1450)],COL['black'],6); T(1970,1326,'+',19,'#fff','middle',700); T(2002,1326,'\u2212',19,'#fff','middle',700); T(1970,1476,'+',22,COL['red'],'middle',700); T(2002,1476,'\u2212',22,INK,'middle',700)
T(1801,1516,'Two sockets look the same.',16); T(1801,1538,'Use Bat. On it, + is the',16); T(1801,1560,'contact nearer the middle',16); T(1801,1582,'of the board, \u2212 the one',16); T(1801,1604,'nearer its edge.',16); T(1801,1632,'Plug: SH1.25',15,DIM)
inset(2080,270,'S1, three pins','from the front, lever at left')
R(2140,1290,56,170,'#D9DDE1',INK,2.4,4); R(2106,1296,34,40,'#4F545A','#4F545A',1,4); T(2100,1282,'on',16,DIM)
for y,c,l,u in((1320,COL['red'],'to radio',15),(1375,COL['red'],'from A',14),(1430,None,'empty',0)):
    R(2196,y-5,34,10,'#C8A24A',INK,1.4,1)
    if c: P([(2230,y),(2250,y)],c,7); 
    else: X(2242,y,8)
    T(2258,y+6,l,15.5,INK if c else WARN,w=600)
T(2096,1500,'Lever up joins the middle',16); T(2096,1522,'pin to the top pin. Lever',16); T(2096,1544,'down joins it to the',16); T(2096,1566,'bottom pin, so the radio',16); T(2096,1588,'is off.',16); T(2096,1626,'Pins are 2.5 mm apart',15,DIM)
T(185,1075,'Wire numbers match',18,w=700); T(185,1099,'sheets 1 and 3',18,w=700)
for i,(c,l) in enumerate((('red','plus, or 3.3 V'),('black','minus, ground'),('green','to U1 from radio; to GPS RX'),('yellow','to radio RX; compass clock'),('white','from GPS TX'),('blue','compass data'))):
    y=1130+i*28
    if c=='white': P([(189,y),(235,y)],'#4B535C',7); P([(189,y),(235,y)],'#fff',4)
    else: P([(189,y),(235,y)],COL[c],6)
    T(249,y+6,f'{c}: {l}',17)
pdf.append(save('NOMAD_wiring'))

# ---------------------------------------------------------------- sheet 3: list and checks
head(3,'Wire list and polarity checks','Do the checks in this order. Stop at the first one that is wrong, and find out why before you go on.')
def table(x,y,cols,rows,rh=30,size=17,hd=True):
    w=sum(c[1] for c in cols); R(x,y,w,34,'#22272E','#22272E',1,0); cx=x
    for t,cw in cols: T(cx+10,y+23,t,17,'#fff',w=600); cx+=cw
    y+=34
    for i,r in enumerate(rows):
        n=max(len(c) if isinstance(c,(list,tuple)) else 1 for c in r); h=rh+(n-1)*21; R(x,y,w,h,'#fff' if i%2 else '#F3F6F8','#D5DBE0',1,0); cx=x
        for (t,cw),c in zip(cols,r):
            for k,s in enumerate(c if isinstance(c,(list,tuple)) else [c]):
                if s in COL and t=='Color':
                    if s=='white': P([(cx+12,y+rh/2),(cx+44,y+rh/2)],'#4B535C',8); P([(cx+13,y+rh/2),(cx+43,y+rh/2)],'#fff',4.5)
                    else: P([(cx+12,y+rh/2),(cx+44,y+rh/2)],COL[s],7)
                    T(cx+56,y+rh/2+6,s,size)
                else: T(cx+10,y+rh/2+6+k*21,s,size,w=700 if t in('No.','Check') and k==0 else 400)
            cx+=cw
        y+=h
    return y
T(50,140,'Wires',23,w=700)
ye=table(50,156,[('No.',50),('Color',115),('AWG',60),('From',240),('To',250),('Carries',300)],[(str(n),w[0],str(w[1]),w[2],w[3],w[4]) for n,w in WIRES.items()],39,16.5)
T(50,ye+48,'Leave these empty',23,w=700)
for i,s in enumerate(['S1: the bottom pin','U1: RTC socket, SPK socket, second USB socket, all other pins of P1. Pins 1 and 3 carry 5 V','U2: Sol socket, J3, the other pins of J2, and its USB while a battery is connected','U3: both holes without a name, the 5V hole and the rest of the other row, its USB socket','U4: 3V, INTM, the row CSM CSA IA1 IA2, both small plugs']):
    X(62,ye+80+i*30,6); T(82,ye+86+i*30,s,18)
yb=ye+276; T(50,yb,'Where the pin names come from',23,w=700)
for i,s in enumerate(["U1: Waveshare's schematic, pin table and photo of the board. BAT pin 1 is +, pin 2 is \u2212",
 "U2: Heltec's V4.2 and V4.3 schematics, pin map and board photo. JP2 pin 1 is +, pin 2 is \u2212","U3: SparkFun's own board file and drawing.   U4: Adafruit's own board file and photo",
 'S1: a seller\'s page says the middle pin of an SS12D00 is the common one. Check 1 proves it','BT1: plugs like this are sold wired both ways round, so only a meter can tell. That is check 11','The boards you buy can be a newer version: the names printed on them win over this drawing.']): T(50,yb+32+i*27,s,18,INK if i<5 else WARN,w=400 if i<5 else 600)
x0=1120; T(x0,140,'Polarity and wiring checks',23,w=700)
cols=[('Check',265),('Probes: red, then black',385),('Must read',290),('If not',290)]
SEC=[('A.  Before you solder. No power anywhere. Meter on beep',[
 (['1  Mesh switch S1'],['Middle and top pin','Middle and bottom pin'],['Lever up: beep. Down: silent','Lever up: silent. Down: beep'],['Use the pin that beeps','with the lever up']),
 (['2  Cut-out TH1'],'Its two wires, at room temperature','Beep',['Wrong type: it must be','normally closed']),
 (['3  GPS links','USB-TX and USB-RX'],'The two pads of each cut link','Silent',['Cut deeper, and look','with a lens']),
 (['4  BAT socket on U1'],['Its contact marked \u2212 and pin 40.','Then the one marked + and pin 40'],['Marked \u2212: beep','Marked +: no steady beep'],['Stop. The marks can\'t','be trusted'])],''),
('B.  Wires on U1, their far ends free. USB power into U1, no battery. DC volts',[
 (['5  GPS power'],'End of wire 4, end of wire 5','+3.2 to +3.4 V',['5 V: wrong pin, stop.','Minus: 4 and 5 swapped']),
 (['6  Motion sensor power'],'End of wire 8, end of wire 9','+3.2 to +3.4 V',['5 V: wrong pin, stop.','Minus: 8 and 9 swapped']),
 (['7  Wire 2 to the radio','NOMAD loaded on U1'],'End of wire 2, end of wire 3',['Near 0 V or drifting,','never a steady 3.3 V'],['Don\'t connect the radio:','see the first power-on guide'])],'Unplug USB before you solder the far ends.'),
('C.  All wires soldered. No power anywhere. Meter on beep, then ohms',[
 (['8  Ground wires 3, 5, 9'],['Pin 40 of U1, then GND on U2,','U3 and U4'],'Beep on all three','Wrong hole, or a bad joint'),
 (['9  Power wires 4 and 8'],['3V3 on U3 and VIN on U4,','each against pin 40'],['No steady beep. A short','chirp is a capacitor'],'A short: find it first'),
 (['10  Radio wire 1'],'Pin 31 of U1, pin 6 of J2 on U2','4.5 to 4.9 k\u03a9',['0: R1 is missing.','Open: bad joint'])],''),
('D.  Battery lead. Nothing plugged into U1 or U2. DC volts. Never let the probes touch',[
 (['11  Battery plug alone'],['Contact of the red wire,','contact of the black wire'],'+3.0 to +4.2 V',['Minus: the plug is reversed.','Swap X1\'s two wires']),
 (['12  X1, before the splices'],'End of wire 12, end of wire 16','+3.0 to +4.2 V',['0 V: TH1 or a joint.','Minus: go back to 11']),
 (['13  Plug for BAT on U1'],['The contact that will meet the','+ mark, the one that meets \u2212'],'+3.0 to +4.2 V',['Minus: swap the two','contacts in the plug']),
 (['14  Plug for Bat on U2'],['The contact that will meet the','+ mark, the one that meets \u2212'],['Lever up: +3.0 to +4.2 V','Lever down: 0 V'],['Minus: swap the contacts.','No change: S1 is wrong'])],'Unplug the battery, cover each joint, push in both plugs, and connect the battery last.')]
y=178
for t,rows,after in SEC:
    T(x0,y,t,20,w=700); y=table(x0,y+12,cols,rows,33,17.5)
    if after: T(x0,y+27,after,18,WARN,w=600); y+=30
    y+=34
assert y<H-10,y
pdf.append(save('NOMAD_checks'))
w=PdfWriter()
for b in pdf: w.append(PdfReader(io.BytesIO(b)))
w.add_metadata({'/Title':f'NOMAD wiring, revision {REV}'}); w.write('NOMAD_schematic.pdf')
