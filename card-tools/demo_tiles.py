"""Small Protomaps-style map.pmtiles from an .osm.pbf, for the simulator only. The real card uses ATLAS's own map.pmtiles.
   python3 demo_tiles.py in.osm.pbf out.pmtiles"""
import sys, gzip, osmium, shapely.wkb, mercantile, mapbox_vector_tile as mvt
from shapely.geometry import box, mapping
from shapely.ops import transform
from pmtiles.writer import Writer
from pmtiles.tile import zxy_to_tileid, TileType, Compression
src,dst=sys.argv[1:3]; wkb=osmium.geom.WKBFactory(); F=[]
ROAD={'motorway':'highway','motorway_link':'highway','trunk':'major_road','trunk_link':'major_road','primary':'major_road','primary_link':'major_road','secondary':'medium_road','secondary_link':'medium_road','tertiary':'medium_road','tertiary_link':'medium_road','residential':'minor_road','unclassified':'minor_road','living_street':'minor_road','service':'minor_road','footway':'path','path':'path','cycleway':'path','steps':'path','pedestrian':'path','track':'path'}
def add(layer,geom,z,**p): F.append((layer,geom,z,{k:v for k,v in p.items() if v}))
class H(osmium.SimpleHandler):
    def node(s,n):
        if 'place' in n.tags and 'name' in n.tags: add('places',shapely.wkb.loads(wkb.create_point(n),hex=True),8,**{'pmap:kind':'locality' if n.tags['place'] in('city','town','village') else 'neighbourhood','pmap:kind_detail':n.tags['place'],'name':n.tags['name']})
    def way(s,w):
        try: g=shapely.wkb.loads(wkb.create_linestring(w),hex=True)
        except Exception: return
        h=w.tags.get('highway')
        if h in ROAD:
            k=ROAD[h]; add('roads',g,{'highway':6,'major_road':8,'medium_road':10,'minor_road':12,'path':13}[k] if h!='service' else 14,**{'pmap:kind':k,'pmap:kind_detail':h.replace('_link',''),'name':w.tags.get('name') or w.tags.get('ref'),'pmap:link':1 if h.endswith('_link') else 0})
        elif w.tags.get('waterway') in('river','stream','canal'): add('physical_line',g,10,**{'pmap:kind':w.tags['waterway'],'name':w.tags.get('name')})
        elif w.tags.get('railway')=='rail': add('transit',g,11,**{'pmap:kind':'rail'})
    def area(s,a):
        t=a.tags; k=None
        if t.get('natural')=='water' or t.get('waterway')=='riverbank': k=('water','water')
        elif t.get('leisure') in('park','golf_course','garden','nature_reserve','pitch'): k=('landuse',t['leisure'])
        elif t.get('landuse') in('forest','cemetery','grass','industrial','commercial','residential','retail'): k=('landuse',t['landuse'])
        elif t.get('natural')=='wood': k=('natural','wood')
        elif t.get('amenity') in('hospital','university','school'): k=('landuse',t['amenity'])
        if k:
            try: add(k[0],shapely.wkb.loads(wkb.create_multipolygon(a),hex=True),9,**{'pmap:kind':k[1],'name':t.get('name')})
            except Exception: pass
H().apply_file(src,locations=True)
from shapely.strtree import STRtree
tree=STRtree([f[1] for f in F]); b=[f[1].bounds for f in F if f[0]=='roads']; xs=sorted(x[0] for x in b); ys=sorted(x[1] for x in b); q=len(b)//100; W,S,E,N=xs[q],ys[q],xs[-q-1],ys[-q-1]
tiles={}
for z in range(8,16):
    for t in mercantile.tiles(W,S,E,N,[z]):
        tb=mercantile.bounds(t); px=(tb.east-tb.west)/4096; py=(tb.north-tb.south)/4096; cl=box(tb.west-128*px,tb.south-128*py,tb.east+128*px,tb.north+128*py); L={}
        for i in tree.query(cl):
            l,g,mz,p=F[i]
            if z<mz: continue
            c=g.intersection(cl)
            if c.is_empty: continue
            c=c.simplify(px*(2 if z<14 else 1)); 
            if c.is_empty or (c.geom_type.endswith('Collection')): continue
            L.setdefault(l,[]).append({'geometry':c,'properties':p})
        if L: tiles[zxy_to_tileid(z,t.x,t.y)]=gzip.compress(mvt.encode([{'name':k,'features':v} for k,v in L.items()],default_options={'quantize_bounds':(tb.west,tb.south,tb.east,tb.north),'extents':4096,'y_coord_down':False}))
with open(dst,'wb') as f:
    w=Writer(f)
    for i in sorted(tiles): w.write_tile(i,tiles[i])
    w.finalize({'tile_type':TileType.MVT,'tile_compression':Compression.GZIP,'min_lon_e7':int(W*1e7),'min_lat_e7':int(S*1e7),'max_lon_e7':int(E*1e7),'max_lat_e7':int(N*1e7),'center_zoom':12,'center_lon_e7':int((W+E)*5e6),'center_lat_e7':int((S+N)*5e6),'min_zoom':8,'max_zoom':15},{'attribution':'(c) OpenStreetMap contributors, ODbL'})
print(len(tiles),'tiles',W,S,E,N)
