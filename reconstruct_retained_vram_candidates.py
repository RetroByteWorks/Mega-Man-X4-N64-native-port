#!/usr/bin/env python3
"""Build provisional Normal X retained-VRAM sprite candidates.

This tool decodes the original MMX4 u16 graphics streams using the algorithm
from main/55C4.c, then composes incomplete frames by borrowing only texture
indices missing from the frame's own upload from a selected donor frame.

IMPORTANT: donor choice is a hypothesis, not a runtime-verified upload history.
The default donor (frame 174) is selected because it is a nearby fully decoded
13-tile upload and appears in adjacent animation definitions; this script does
not prove that it was resident in VRAM when frames 175-182 were rendered.
"""
import argparse, hashlib, json, struct
from pathlib import Path
from PIL import Image, ImageDraw


def sha(b): return hashlib.sha256(b).hexdigest()

def decode_gfx(arc, offset, tile_count):
    pos=offset; out=[]; limit=tile_count*64
    for _ in range(limit*4+16):
        if pos+2>len(arc): raise ValueError('truncated flags')
        flags=struct.unpack_from('<H',arc,pos)[0]; pos+=2
        for bit in range(15,-1,-1):
            if not (flags & (1<<bit)):
                if pos+2>len(arc): raise ValueError('truncated literal')
                out.append(struct.unpack_from('<H',arc,pos)[0]); pos+=2
            else:
                if pos+2>len(arc): raise ValueError('truncated token')
                token=struct.unpack_from('<H',arc,pos)[0]; pos+=2
                count=(token & 0xF800)>>11; distance=token & 0x7FF
                if count==0:
                    if pos+2>len(arc): raise ValueError('truncated long count')
                    count=struct.unpack_from('<H',arc,pos)[0]; pos+=2
                if count==0 and distance==0:
                    raw=struct.pack('<%dH'%len(out),*out)
                    if len(out)!=limit: raise ValueError(f'output words {len(out)} != {limit}')
                    return raw
                if distance==0: out.extend([0]*count)
                else:
                    if distance>len(out): raise ValueError('bad back-reference')
                    for _ in range(count): out.append(out[-distance])
            if len(out)>limit: raise ValueError('output exceeds declared size')
    raise ValueError('stream terminator not found')

def palette(arc,pid):
    raw=arc[0x800+pid*32:0x800+(pid+1)*32]
    if len(raw)!=32: raise ValueError('palette outside archive')
    colors=[]
    for i in range(16):
        w=struct.unpack_from('<H',raw,i*2)[0]
        rgb=tuple((((w>>s)&31)*255)//31 for s in (0,5,10))
        colors.append((0,0,0,0) if i==0 or w==0 else (*rgb,255))
    return colors

def tile_pixels(raw, idx, count):
    tx,ty=idx%16,idx//16
    row_tiles=min(16,count-ty*16)
    if row_tiles<=tx: raise ValueError('tile index outside donor upload')
    result=[]; base=ty*16*128
    for y in range(16):
        start=base+y*row_tiles*8+tx*8; row=[]
        for x in range(16):
            b=raw[start+x//2]
            row.append((b&15) if x%2==0 else (b>>4))
        result.append(row)
    return result

def compose(frame, own_raw, own_count, donor_raw, donor_count, arc):
    pieces=frame['pieces']; minx=min(p['offset'][0] for p in pieces); miny=min(p['offset'][1] for p in pieces)
    maxx=max(p['offset'][0]+16 for p in pieces); maxy=max(p['offset'][1]+16 for p in pieces)
    w,h=maxx-minx,maxy-miny; rgba=bytearray(w*h*4); borrowed=[]
    for p in pieces:
        idx=p['texture_index']
        if idx<own_count: raw,count=own_raw,own_count
        else:
            raw,count=donor_raw,donor_count; borrowed.append(idx)
        if raw is None or idx>=count: continue
        tile=tile_pixels(raw,idx,count); pal=palette(arc,p['palette_id'])
        dx,dy=p['offset']
        for y in range(16):
            for x in range(16):
                sx=15-x if p.get('flip_x') else x; sy=15-y if p.get('flip_y') else y
                c=pal[tile[sy][sx]]
                if c[3]:
                    at=((dy-miny+y)*w+(dx-minx+x))*4; rgba[at:at+4]=bytes(c)
    return Image.frombytes('RGBA',(w,h),bytes(rgba)),sorted(set(borrowed))

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--archive',default='/mnt/data/PL00_U.ARC')
    ap.add_argument('--manifest',default='/mnt/data/manifest.json')
    ap.add_argument('--donor',type=int,default=174)
    ap.add_argument('--out',default='/mnt/data/retained_vram_candidates')
    args=ap.parse_args()
    arc=Path(args.archive).read_bytes(); m=json.loads(Path(args.manifest).read_text()); frames=m['frames']
    if sha(arc)!=m['source']['archive_sha256']: raise SystemExit('Archive SHA-256 does not match manifest')
    donor=frames[args.donor]
    donor_raw=decode_gfx(arc,donor['graphics_stream_offset'],donor['graphics_tile_count'])
    if sha(donor_raw)!=donor['decoded_graphics_sha256']: raise SystemExit('Donor decoded hash mismatch')
    out=Path(args.out); out.mkdir(parents=True,exist_ok=True)
    report={'archive_sha256':sha(arc),'donor_frame':args.donor,'donor_decoded_sha256':sha(donor_raw),
            'donor_tile_count':donor['graphics_tile_count'],'donor_hypothesis_verified_at_runtime':False,'frames':[]}
    thumbs=[]
    for fid in range(175,183):
        f=frames[fid]; own=decode_gfx(arc,f['graphics_stream_offset'],f['graphics_tile_count'])
        im,borrowed=compose(f,own,f['graphics_tile_count'],donor_raw,donor['graphics_tile_count'],arc)
        path=out/f'normal_x_frame_{fid:03d}_candidate_donor_{args.donor:03d}.png'; im.save(path)
        report['frames'].append({'frame_id':fid,'image':path.name,'dimensions':list(im.size),
                                 'own_upload_tiles':f['graphics_tile_count'],'borrowed_texture_indices':borrowed,
                                 'manifest_missing_indices':f.get('missing_texture_indices',[]),
                                 'pixels_verified':False,'note':'Provisional composition; donor VRAM residency not proven.'})
        thumbs.append((fid,im))
    cell=192; sheet=Image.new('RGB',(4*220,2*230),(35,35,35)); d=ImageDraw.Draw(sheet)
    for n,(fid,im) in enumerate(thumbs):
        im.thumbnail((cell,cell),Image.Resampling.NEAREST)
        x=(n%4)*220+14+(cell-im.width)//2; y=(n//4)*230+25+(cell-im.height)//2
        sheet.paste(im,(x,y),im); d.text(((n%4)*220+14,(n//4)*230+7),f'Frame {fid} — donor {args.donor}',fill='white')
    sheet.save(out/'candidate_contact_sheet.png')
    (out/'candidate_report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
if __name__=='__main__': main()
