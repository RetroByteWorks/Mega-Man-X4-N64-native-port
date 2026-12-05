#!/usr/bin/env python3
"""Export Normal X piece/frame reconstructions with explicit resident-VRAM provenance.

The archive decoder and frame table layout are delegated to the existing X
export modules. No runtime upload history is inferred from an untimed VRAM dump.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import struct
import tempfile
from collections import defaultdict
from pathlib import Path

from PIL import Image, ImageDraw

import export_x_frame as base
import export_x_animation_batch as batch

ROOT=base.ROOT
DEFAULT_ARCHIVE=base.DEFAULT_ARCHIVE
DEFAULT_OUT=ROOT/'output/normal_x_reconstruction_export'
DEFAULT_CATALOG=ROOT/'output/character_asset_extraction/x/normal/animation_catalog/normal_x_animation_catalog.json'
DEFAULT_DATABASE=ROOT/'output/normal_x_vram_asset_database/normal_x_vram_asset_database.json'
PROTOTYPE=ROOT/'output/normal_x_assembly_prototype'
EXPECTED_ARCHIVE_SHA256='92b2a3209ad6603cf519616dc580400434271f87e8e7129495430c04d0d1c35a'
PARTS_DRAW_ORDER=base.PARTS_DRAW_ORDER
VRAM_BYTES=1024*512*2

def parse_int(value:str)->int:
    try:return int(value,0)
    except ValueError as exc:raise argparse.ArgumentTypeError(f'invalid integer {value!r}; use decimal or 0x prefix') from exc

def sha(data:bytes)->str:return hashlib.sha256(data).hexdigest()

def tile_raw_from_payload(words:list[int],tile:int,tile_count:int)->bytes:
    """Preserve the exact 64 little-endian words in the variable-width upload strip."""
    strip,column=divmod(tile,16);strip_tiles=min(16,tile_count-strip*16)
    if tile<0 or strip_tiles<=column:raise ValueError(f'tile {tile} is outside a {tile_count}-tile decoded payload')
    row_words=strip_tiles*4;start=strip*1024
    packed=[]
    for y in range(16):
      off=start+y*row_words+column*4
      if off+4>len(words):raise ValueError(f'tile {tile} row {y} exceeds decoded payload')
      packed.extend(words[off:off+4])
    return struct.pack('<64H',*packed)

def tile_indices(raw:bytes)->list[int]:
    if len(raw)!=128:raise ValueError(f'expected 128 packed tile bytes, got {len(raw)}')
    words=struct.unpack('<64H',raw)
    return [words[y*4+x//4]>>((x&3)*4)&15 for y in range(16) for x in range(16)]

def capture_raw_tile(vram_words:tuple[int,...],tile:int)->bytes:
    """Read the exact 16x16 packed tile at the player's known texture-page coordinate."""
    rect=batch.tile_rect(tile);x0=rect['x_word'];y0=rect['y']
    if x0<0 or x0+4>1024 or y0<0 or y0+16>512:raise ValueError(f'tile {tile} VRAM rectangle is outside 1024x512 words: {rect}')
    packed=[]
    for y in range(16):
      start=(y0+y)*1024+x0;packed.extend(vram_words[start:start+4])
    return struct.pack('<64H',*packed)

def palette_words_for(clut:int,source:str,palette_bank:bytes,vram_words:tuple[int,...]|None)->tuple[list[int],dict]:
    clut_x=(clut&0x3f)*16;clut_y=(clut>>6)&0x1ff
    if clut_x+16>1024 or clut_y>=512:raise ValueError(f'CLUT 0x{clut:04x} is outside 1024x512 VRAM')
    if source=='vram':
      if vram_words is None:raise ValueError('--palette-source vram requires --vram')
      words=list(vram_words[clut_y*1024+clut_x:clut_y*1024+clut_x+16])
      if len(words)!=16:raise ValueError(f'CLUT 0x{clut:04x} capture row is truncated')
      return words,{'kind':'raw_vram_capture','clut_xy_words':[clut_x,clut_y],'runtime_timing':'capture time unknown'}
    if clut not in (0x7843,0x7844):
      raise ValueError(f'archive palette slot 9 is verified only for CLUT 0x7843/0x7844; CLUT 0x{clut:04x} needs --palette-source vram')
    start=16 if clut==0x7843 else 32
    all_words=list(struct.unpack(f'<{len(palette_bank)//2}H',palette_bank[:len(palette_bank)&~1]))
    if start+16>len(all_words):raise ValueError(f'archive palette slot 9 lacks 16 entries for CLUT 0x{clut:04x}')
    return all_words[start:start+16],{'kind':'archive_palette_slot_9','word_offset':start,'clut_xy_words':[clut_x,clut_y]}

def piece_image(raw:bytes,colors:list[tuple[int,int,int]],flags:int,facing:str)->Image.Image:
    pixels=tile_indices(raw);flip=bool(flags&0x40)^(facing=='right');im=Image.new('RGBA',(16,16))
    for y in range(16):
      for x in range(16):
        ci=pixels[y*16+x];im.putpixel((15-x if flip else x,y),tuple(colors[ci])+((0 if ci==0 else 255),))
    return im

def render_piece_set(pieces:list[dict],sources:dict[tuple[int,int],dict],palettes:dict[str,dict],facing:str,
                     canvas_bounds:tuple[int,int,int,int]|None=None)->tuple[Image.Image,tuple[int,int,int,int]]:
    ordered=[(sub,p) for sub in PARTS_DRAW_ORDER for p in sorted((x for x in pieces if x['subtable']==sub),key=lambda x:x['piece_index'])]
    if not ordered:raise ValueError('frame has no descriptors in subtables 5–8')
    if facing=='right':left=-max(p['dx'] for _,p in ordered)-16;right=-min(p['dx'] for _,p in ordered)
    else:left=min(p['dx'] for _,p in ordered);right=max(p['dx']+16 for _,p in ordered)
    top=min(p['dy'] for _,p in ordered);bottom=max(p['dy']+16 for _,p in ordered)
    bounds=canvas_bounds or (left,top,right,bottom);canvas=Image.new('RGBA',(bounds[2]-bounds[0],bounds[3]-bounds[1]),(0,0,0,0))
    for _,p in ordered:
      src=sources[(p['subtable'],p['piece_index'])]
      if not src.get('raw_bytes'):raise ValueError(f"missing source bytes for subtable {p['subtable']} piece {p['piece_index']} tile {p['tile_index']}")
      clut=src['clut'];pal=palettes.get(f'{clut:04x}')
      if pal is None:raise ValueError(f'missing palette for CLUT 0x{clut:04x}')
      sx=-p['dx']-16 if facing=='right' else p['dx'];im=piece_image(src['raw_bytes'],pal['rgb'],p['flags'],facing)
      canvas.alpha_composite(im,(sx-bounds[0],p['dy']-bounds[1]))
    return canvas,bounds

def overlay_candidate_warning(image:Image.Image,label:str)->Image.Image:
    out=Image.new('RGBA',(image.width,image.height+20),(80,18,18,255));out.alpha_composite(image,(0,20))
    ImageDraw.Draw(out).text((4,3),label,fill=(255,235,220,255));return out

def descriptor_bounds(pieces:list[dict],facing:str)->tuple[int,int,int,int]:
    if not pieces:return (0,0,1,1)
    if facing=='right':left=-max(p['dx'] for p in pieces)-16;right=-min(p['dx'] for p in pieces)
    else:left=min(p['dx'] for p in pieces);right=max(p['dx']+16 for p in pieces)
    top=min(p['dy'] for p in pieces);bottom=max(p['dy']+16 for p in pieces)
    return left,top,right,bottom

def load_capture(path:Path|None)->tuple[bytes|None,tuple[int,...]|None]:
    if path is None:return None,None
    raw=path.read_bytes()
    if len(raw)!=VRAM_BYTES:raise ValueError(f'raw VRAM capture must be exactly 1 MiB (1024x512 little-endian 16-bit words); got {len(raw)} bytes')
    return raw,struct.unpack('<524288H',raw)

def compare_images(a:Path,b:Path)->dict:
    if not a.exists() or not b.exists():return {'status':'missing_preview','a':str(a),'b':str(b)}
    with Image.open(a) as ia,Image.open(b) as ib:
      aa=ia.convert('RGBA');bb=ib.convert('RGBA')
      if aa.size!=bb.size:return {'status':'dimension_mismatch','dimensions':[list(aa.size),list(bb.size)]}
      equal=aa.tobytes()==bb.tobytes()
      return {'status':'pixel_exact' if equal else 'pixel_difference','dimensions':list(aa.size)}

def main()->None:
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive',type=Path,default=DEFAULT_ARCHIVE)
    parser.add_argument('--catalog',type=Path,default=DEFAULT_CATALOG)
    parser.add_argument('--database',type=Path,default=DEFAULT_DATABASE)
    parser.add_argument('--out-dir',type=Path,default=DEFAULT_OUT)
    parser.add_argument('--frame',type=parse_int,action='append',default=[],help='frame ID; repeatable')
    parser.add_argument('--animation',type=parse_int,action='append',default=[],help='animation ID; repeatable, e.g. 0x05')
    parser.add_argument('--validation-suite',action='store_true',help='include 0x05, 0x08, 0x58–0x5B and diagnostic frames 105,175–182')
    parser.add_argument('--facing',choices=('left','right'),default='left')
    parser.add_argument('--arm-type',type=int,choices=(0,1,2),default=0)
    parser.add_argument('--normal-clut',type=parse_int,default=0x7843)
    parser.add_argument('--alternate-arm-clut',type=parse_int,default=0x7844)
    parser.add_argument('--palette-source',choices=('archive','vram'),default='archive')
    parser.add_argument('--vram',type=Path,help='raw 1 MiB 1024x512 little-endian PS1 VRAM dump')
    parser.add_argument('--allow-vram-candidates',action='store_true',help='compose capture-backed candidate previews; outputs remain explicitly incomplete')
    args=parser.parse_args()
    if args.allow_vram_candidates and not args.vram:parser.error('--allow-vram-candidates requires --vram')
    if args.palette_source=='vram' and not args.vram:parser.error('--palette-source vram requires --vram')
    if args.normal_clut<0 or args.normal_clut>0xffff or args.alternate_arm_clut<0 or args.alternate_arm_clut>0xffff:parser.error('CLUT values must fit 16 bits')
    if args.out_dir.exists() and any(args.out_dir.iterdir()):base.fail(f'refusing to overwrite output directory contents: {args.out_dir}')
    for p in (args.archive,args.catalog,args.database):
      if not p.exists():base.fail(f'missing required source: {p}')
    catalog=json.loads(args.catalog.read_text());db=json.loads(args.database.read_text())
    config=catalog.get('configuration',{})
    if config.get('archive')!='PL00_U.ARC' or config.get('resource_configuration')!='unk37 == 0' or config.get('arm_type')!=0:
      base.fail(f"catalog is not the established Normal X configuration: {config}")
    archive_bytes=args.archive.read_bytes();archive_sha=sha(archive_bytes)
    if archive_sha!=EXPECTED_ARCHIVE_SHA256:base.fail(f'archive SHA-256 {archive_sha} differs from established PL00_U.ARC {EXPECTED_ARCHIVE_SHA256}')
    sections=base.read_archive(args.archive);gfx,frame_table,palette_bank=sections[2],sections[3],sections[9]
    capture_bytes,vram_words=load_capture(args.vram)
    animations={a['animation_id']:a for a in catalog['animations']}
    selected_animation_ids=set(args.animation)
    target_suite={0x05,0x08,0x58,0x59,0x5a,0x5b}
    if args.validation_suite or (not args.animation and not args.frame):selected_animation_ids|=target_suite
    unknown=selected_animation_ids-set(animations)
    if unknown:base.fail('unknown Normal X animation IDs: '+', '.join(f'0x{x:02X}' for x in sorted(unknown)))
    animation_items=[animations[x] for x in sorted(selected_animation_ids)]
    frame_ids=set(args.frame)
    for a in animation_items:frame_ids.update(s['frame_id'] for s in a['steps'])
    validation_diagnostics=set()
    if args.validation_suite or (not args.animation and not args.frame):validation_diagnostics={105,*range(175,183)};frame_ids|=validation_diagnostics
    frame_count=db.get('archive_decode',{}).get('graphics_frame_count')
    if frame_count is not None and any(i<0 or i>=frame_count for i in frame_ids):base.fail(f'frame IDs must be in [0,{frame_count-1}]')
    args.out_dir.mkdir(parents=True,exist_ok=True)
    for d in ('frames','pieces','contacts'):(args.out_dir/d).mkdir(exist_ok=True)
    # Read any source metadata for exact archive offsets. The low-level decoder
    # remains export_x_frame's established implementation.
    gfx_table_base=struct.unpack_from('<I',gfx)[0];frame_rows={f['frame_id']:f for f in db['frames']}
    decoded={};source_entries={};dep_rows=[];frame_meta={}
    shared_asset_rows={a['asset_id']:a for a in json.loads((ROOT/'output/x_armor_shared_asset_database/shared_asset_database.json').read_text())['assets']} if (ROOT/'output/x_armor_shared_asset_database/shared_asset_database.json').exists() else {}
    for fid in sorted(frame_ids):
      if fid not in frame_rows:base.fail(f'frame {fid} absent from verified Normal X database')
      off,tile_count=base.frame_entry(gfx,fid);word_count=tile_count*64
      words=base.decompress_gfx(gfx,gfx_table_base+off,word_count)
      if len(words)!=word_count:base.fail(f'frame {fid}: decoded {len(words)} words, expected {word_count}')
      decoded[fid]=words
      frame_word=struct.unpack_from('<I',gfx,gfx_table_base+fid*4)[0]
      entry={'frame_id':fid,'entry_word':f'0x{frame_word:08x}','compressed_offset_in_graphics_slot':frame_word&0xfffff,
         'graphics_slot':2,'decoded_tile_count':tile_count,'decoded_word_count':len(words),
         'archive_absolute_offset':0x1d000+gfx_table_base+(frame_word&0xfffff),'archive_sha256':archive_sha}
      source_entries[fid]=entry
      all_pieces=[]
      for sub in (5,6,7,8):
        for piece in base.decode_frame_table(frame_table,sub,fid):all_pieces.append({**piece,'subtable':sub})
      tile_sources={};frame_deps=[]
      for sub,piece in [(s,p) for s in PARTS_DRAW_ORDER for p in sorted((z for z in all_pieces if z['subtable']==s),key=lambda x:x['piece_index'])]:
        tile=piece['tile_index'];rect=batch.tile_rect(tile)
        saved=next((x for x in frame_rows[fid]['piece_descriptors'] if x['subtable']==sub and x['piece_index']==piece['piece_index']),None)
        if saved and saved.get('texture_vram_rect') and saved['texture_vram_rect']!={**rect,'height_rows':16}:
          # Coordinates from the database are authoritative if older tile_rect metadata used a different width key.
          if saved['texture_vram_rect'].get('x_word')!=rect['x_word'] or saved['texture_vram_rect'].get('y')!=rect['y']:
            base.fail(f'frame {fid} subtable {sub} piece {piece["piece_index"]}: tile coordinate mismatch {saved["texture_vram_rect"]} vs {rect}')
        try:raw=tile_raw_from_payload(words,tile,tile_count);source={'kind':'frame_graphics_payload','confidence':'exact decoded source payload','frame_id':fid,'tile_index':tile,'raw_tile_sha256':sha(raw)}
        except ValueError as exc:
          raw=None;source={'kind':'unresolved_resident_vram','confidence':'unresolved','missing_tile_index':tile,'required_vram_rect':rect,'reason':str(exc)}
          if args.allow_vram_candidates:
            raw=capture_raw_tile(vram_words,tile);source={'kind':'raw_vram_capture_candidate','capture':str(args.vram),'capture_sha256':sha(capture_bytes),'tile_index':tile,
              'required_vram_rect':rect,'raw_tile_sha256':sha(raw),'runtime_upload_order_established':False,'confidence':'capture bytes exact; relation to frame runtime history unverified'}
          dep={'frame_id':fid,'subtable':sub,'piece_index':piece['piece_index'],'tile_index':tile,'reason':'tile index is outside this frame graphics payload; required source is prior resident VRAM or a synchronized upload capture',
            'required_vram_rect':rect,'payload_tile_count':tile_count,'runtime_upload_order_established':False,'capture_candidate_available':bool(args.vram),
            'candidate_bytes_included':bool(args.allow_vram_candidates)}
          frame_deps.append(dep);dep_rows.append(dep)
        if raw is not None:
          aid='tile-sha256:'+sha(raw);existing=shared_asset_rows.get(aid)
          if source['kind']=='frame_graphics_payload' and existing and bytes.fromhex(existing['raw_packed_words_le_hex'])!=raw:
            base.fail(f'frame {fid} tile {tile}: shared asset database bytes disagree with decoded archive payload')
          if saved and saved.get('tile_payload_sha256') and saved['tile_payload_sha256']!=sha(raw):
            base.fail(f'frame {fid} subtable {sub} piece {piece["piece_index"]}: database tile hash mismatch')
        base_clut=args.alternate_arm_clut if sub==7 and args.arm_type==2 else args.normal_clut
        tile_sources[(sub,piece['piece_index'])]=dict(raw_bytes=raw,source=source,clut=base_clut+piece['clut_delta'])
      frame_meta[fid]={'frame_id':fid,'catalog_status':frame_rows[fid]['catalog_status'],'tile_count':tile_count,'source_payload':entry,
        'descriptors':all_pieces,'dependencies':frame_deps,'tile_sources':tile_sources}
    # Build per-piece palette state and images. A missing palette is an explicit
    # blocker and cannot be hidden behind transparent pixels.
    palette_cache={};palette_errors=[]
    def clut_for(sub:int,delta:int)->int:
      selected=args.alternate_arm_clut if sub==7 and args.arm_type==2 else args.normal_clut
      return selected+delta
    def palette_for(clut:int)->dict:
      key=f'{clut:04x}'
      if key not in palette_cache:
        words,provenance=palette_words_for(clut,args.palette_source,palette_bank,vram_words)
        rgb=[batch.base.color_from_bgr555(x) for x in words]
        palette_cache[key]={'clut':clut,'clut_xy_words':[(clut&0x3f)*16,(clut>>6)&0x1ff],
          'raw_bgr555_words':[f'0x{x:04x}' for x in words],'rgb':[list(x) for x in rgb],
          'stp_bits':[bool(x&0x8000) for x in words],'source':provenance}
      return palette_cache[key]
    frame_records=[];pieces_out=[];frame_images={};render_counts=defaultdict(int)
    for fid in sorted(frame_ids):
      info=frame_meta[fid];pieces=info['descriptors'];sources=info['tile_sources'];palette_by_piece={};resolved=True
      piece_metadata=[]
      ordered=[(s,p) for s in PARTS_DRAW_ORDER for p in sorted((z for z in pieces if z['subtable']==s),key=lambda x:x['piece_index'])]
      for order,(sub,piece) in enumerate(ordered):
        clut=clut_for(sub,piece['clut_delta']);raw=sources[(sub,piece['piece_index'])]['raw_bytes']
        try:palette=palette_for(clut)
        except ValueError as exc:
          palette_errors.append({'frame_id':fid,'subtable':sub,'piece_index':piece['piece_index'],'clut':f'0x{clut:04x}','reason':str(exc)});palette=None
        if raw is None or palette is None:resolved=False
        stem=f'frame_{fid:03d}_piece_{order:02d}_sub{sub}_tile_{piece["tile_index"]}'
        piece_path=None
        if raw is not None and palette is not None:
          im=piece_image(raw,[tuple(x) for x in palette['rgb']],piece['flags'],args.facing)
          piece_path=Path('pieces')/(stem+'.png');im.save(args.out_dir/piece_path)
          piece_metadata.append({'frame_id':fid,'piece_index':piece['piece_index'],'subtable':sub,'draw_order':order,'tile_index':piece['tile_index'],
            'dimensions_pixels':[16,16],'offset_xy':[piece['dx'],piece['dy']],'screen_relative_xy':[-piece['dx']-16 if args.facing=='right' else piece['dx'],piece['dy']],
            'flags':piece['flags'],'horizontal_flip':bool(piece['flags']&0x40)^(args.facing=='right'),'clut_delta':piece['clut_delta'],
            'clut':f'0x{clut:04x}','clut_xy_words':palette['clut_xy_words'],'palette_source':palette['source'],
            'texture_vram_rect':batch.tile_rect(piece['tile_index']),'source':sources[(sub,piece['piece_index'])]['source'],
            'raw_tile_sha256':sha(raw),'piece_png':piece_path.as_posix(),'confidence':'capture candidate' if sources[(sub,piece['piece_index'])]['source']['kind']=='raw_vram_capture_candidate' else 'verified source payload'})
        else:
          piece_metadata.append({'frame_id':fid,'piece_index':piece['piece_index'],'subtable':sub,'draw_order':order,'tile_index':piece['tile_index'],
            'dimensions_pixels':[16,16],'offset_xy':[piece['dx'],piece['dy']],'flags':piece['flags'],'clut':f'0x{clut:04x}',
            'texture_vram_rect':batch.tile_rect(piece['tile_index']),'source':sources[(sub,piece['piece_index'])]['source'],
            'missing_palette':palette is None,'piece_png':None,'confidence':'unresolved'})
        if palette is not None:palette_by_piece[(sub,piece['piece_index'])]=palette
      complete=resolved and not info['dependencies']
      candidate=any(s['source']['kind']=='raw_vram_capture_candidate' for s in sources.values())
      canvas_bounds=descriptor_bounds(pieces,args.facing)
      assembled_path=None;renderer='none'
      if resolved:
        if complete and args.palette_source=='archive' and args.normal_clut==base.NORMAL_CLUT and args.alternate_arm_clut==base.ALT_ARM_CLUT:
          # The existing batch renderer remains the reference implementation for
          # every fully uploaded frame. Its outputs are staged outside the target.
          with tempfile.TemporaryDirectory(prefix='normal_x_batch_') as td:
            assembled,_=batch.render_frame(gfx,frame_table,palette_bank,fid,args.facing,args.arm_type,Path(td))
          renderer='export_x_animation_batch.render_frame'
        else:
          assembled,bounds=render_piece_set(pieces,sources,palette_cache,args.facing)
          renderer='resident-aware adaptation of export_x_animation_batch.render_frame'
        if candidate:assembled=overlay_candidate_warning(assembled,'VRAM CANDIDATE — runtime history unknown')
        assembled_path=Path('frames')/(f'frame_{fid:03d}.candidate.png' if candidate else f'frame_{fid:03d}.png')
        assembled.save(args.out_dir/assembled_path)
        with Image.open(args.out_dir/assembled_path) as check:
          if check.mode!='RGBA':raise ValueError(f'assembled frame {fid} has non-RGBA mode {check.mode}')
          check.verify()
        frame_images[fid]=args.out_dir/assembled_path;render_counts['candidate' if candidate else 'complete']+=1
      else:render_counts['incomplete']+=1
      refs=[{'animation_id':a['animation_id'],'animation_id_hex':a['animation_id_hex'],'step':r['step'],'duration':r['duration']}
        for a in animation_items for r in a['steps'] if r['frame_id']==fid]
      metadata={'frame_id':fid,'armor_identity':'Normal X','archive':'PL00_U.ARC','resource_configuration':'unk37 == 0','arm_type':args.arm_type,
        'facing':args.facing,'source_payload':info['source_payload'],'graphics_payload_tile_count':info['tile_count'],
        'draw_order_subtables':list(PARTS_DRAW_ORDER),'piece_count':len(pieces),'assembled_status':'candidate_incomplete' if candidate else ('complete_source_payload' if complete and resolved else 'incomplete'),
        'rendered_complete':bool(complete and resolved and not candidate),'candidate_vram_used':candidate,'renderer':renderer,
        'palette_source':args.palette_source,'normal_clut':f'0x{args.normal_clut:04x}','alternate_arm_clut':f'0x{args.alternate_arm_clut:04x}',
        'canvas_bounds_xyxy':list(canvas_bounds),'source_canvas_dimensions':[canvas_bounds[2]-canvas_bounds[0],canvas_bounds[3]-canvas_bounds[1]],
        'assembled_dimensions':[canvas_bounds[2]-canvas_bounds[0],canvas_bounds[3]-canvas_bounds[1]+(20 if candidate and resolved else 0)],
        'palette_entries_stp_bits_preserved_but_not_applied':True,'palette_index_zero_transparent':True,
        'animation_references':[{'animation_id':r['animation_id'],'animation_id_hex':r['animation_id_hex'],'step':r['step'],'duration':r['duration']} for r in refs],
        'pieces':piece_metadata,'unresolved_dependencies':info['dependencies'],'assembled_png':assembled_path.as_posix() if assembled_path else None}
      json_path=args.out_dir/'frames'/f'frame_{fid:03d}.json';json_path.write_text(json.dumps(metadata,indent=2)+'\n')
      frame_records.append(metadata)
    # Preserve animation source timing and duplicate frame occurrences.
    animation_records=[]
    prototype_comparisons=[]
    for anim in animation_items:
      steps=[]
      for step in anim['steps']:
        fid=step['frame_id'];meta=next(x for x in frame_records if x['frame_id']==fid)
        steps.append({'step':step['step'],'duration':step['duration'],'event':step['event'],'relative_step':step['relative_step'],
          'frame_id':fid,'frame_status':meta['assembled_status'],'assembled_png':meta['assembled_png'],'frame_json':f'frames/frame_{fid:03d}.json'})
        if fid in frame_images and args.facing=='left' and args.arm_type==0 and args.palette_source=='archive' and args.normal_clut==base.NORMAL_CLUT:
          prev=PROTOTYPE
          name=next((n for n,ids in {'idle':[5],'walking':[8],'shooting':[0x58,0x59,0x5a,0x5b]}.items() if anim['animation_id'] in ids),None)
          if name:
            item=next((x for x in readj(PROTOTYPE/'assembled_pose_inventory.json')['preview_records'] if x['sequence']==name and x['animation_id']==anim['animation_id'] and x['step']==step['step'] and x['frame_id']==fid),None)
            if item:
              result=compare_image_files(frame_images[fid],prev/item['tight_preview'])
              prototype_comparisons.append({'animation_id':anim['animation_id_hex'],'step':step['step'],'frame_id':fid,**result})
      animation_records.append({'animation_id':anim['animation_id'],'animation_id_hex':anim['animation_id_hex'],'classification':anim['classification'],
        'source_table':anim['source_table'],'step_count':len(steps),'steps':steps})
    # Contact sheets never imply completeness: incomplete frame slots are labeled.
    contacts=[]
    for anim in animation_records:
      entries=[]
      for step in anim['steps']:
        entries.append(step)
      cols=7;cell_w=128;cell_h=116;rows=(len(entries)+cols-1)//cols
      sheet=Image.new('RGB',(min(cols,len(entries))*cell_w,rows*cell_h+26),(38,40,48));draw=ImageDraw.Draw(sheet)
      draw.text((5,4),f"Normal X animation {anim['animation_id_hex']} — incomplete/candidate states are labeled",fill='white')
      for idx,step in enumerate(entries):
        col,row=idx%cols,idx//cols;x=col*cell_w;y=26+row*cell_h
        draw.text((x+3,y+2),f"s{step['step']} f{step['frame_id']} d{step['duration']}",fill='white')
        if step['assembled_png']:
          im=Image.open(args.out_dir/step['assembled_png']).convert('RGBA');scale=max(1,min(3,(cell_w-8)//im.width,(cell_h-28)//im.height));im=im.resize((im.width*scale,im.height*scale),Image.Resampling.NEAREST)
          sheet.paste(im,(x+(cell_w-im.width)//2,y+20),im)
        else:draw.text((x+8,y+45),'INCOMPLETE',fill=(255,150,125))
      path=Path('contacts')/f"animation_{anim['animation_id']:02x}.png";sheet.save(args.out_dir/path)
      with Image.open(args.out_dir/path) as im:im.verify()
      contacts.append(path.as_posix())
    output={'schema_version':1,'scope':'Normal X archive reconstruction export','archive':str(args.archive),'archive_sha256':archive_sha,
      'normal_x_configuration':config,'facing':args.facing,'arm_type':args.arm_type,'normal_clut':f'0x{args.normal_clut:04x}',
      'alternate_arm_clut':f'0x{args.alternate_arm_clut:04x}','palette_source':args.palette_source,'raw_vram_capture':str(args.vram) if args.vram else None,
      'raw_vram_sha256':sha(capture_bytes) if capture_bytes else None,'allow_vram_candidates':args.allow_vram_candidates,
      'draw_order_subtables':list(PARTS_DRAW_ORDER),'animations':animation_records,'frames':frame_records,'palettes':list(palette_cache.values()),
      'unresolved_dependencies':dep_rows,'palette_errors':palette_errors,'contacts':contacts,
      'prototype_pixel_comparisons':prototype_comparisons,'validation_counts':dict(render_counts),
      'validation_policy':'candidate capture bytes and all missing source tiles remain explicitly unverified; rendered_complete is false for candidates.'}
    (args.out_dir/'normal_x_reconstruction.json').write_text(json.dumps(output,indent=2)+'\n')
    write_report(args.out_dir,output,prototype_comparisons)
    validate_outputs(args.out_dir,output)
    print(f"Exported {len(frame_records)} frames: {dict(render_counts)}; unresolved descriptor dependencies={len(dep_rows)}; prototype pixel exact={sum(x['status']=='pixel_exact' for x in prototype_comparisons)}/{len(prototype_comparisons)}")

def compare_image_files(a:Path,b:Path)->dict:
    if not b.exists():return {'status':'prototype_preview_missing','prototype_path':str(b)}
    with Image.open(a) as x,Image.open(b) as y:
      xx=x.convert('RGBA');yy=y.convert('RGBA')
      if xx.size!=yy.size:return {'status':'dimension_mismatch','dimensions':[list(xx.size),list(yy.size)]}
      return {'status':'pixel_exact' if xx.tobytes()==yy.tobytes() else 'pixel_difference','dimensions':list(xx.size)}

def readj(path:Path):return json.loads(path.read_text())

def write_report(out:Path,data:dict,comparisons:list[dict])->None:
    exact=sum(x['status']=='pixel_exact' for x in comparisons);different=sum(x['status']=='pixel_difference' for x in comparisons)
    frame_map={f['frame_id']:f for f in data['frames']}
    diag=[frame_map[x] for x in sorted(set(frame_map)&{105,*range(175,183)})]
    lines=['# Normal X Reconstruction Export Report','','## Inputs and verified pipeline','',
      '- Normal X identity is checked from the supplied catalog: `PL00_U.ARC`, `unk37 == 0`, arm_type 0, Normal X base CLUT 0x7843.',
      '- Archive parsing, compression, frame-entry parsing, descriptor-table parsing, pixel sampling, tile-coordinate mapping, and BGR555 conversion reuse `export_x_frame.py`.',
      '- Complete payload-backed rendering reuses `export_x_animation_batch.render_frame`; resident-aware composition is only used for explicit VRAM candidates or non-default CLUT/palette settings.',
      '- Overlay calls are emitted in source order 8 → 5 → 7 → 6. Descriptor order within each frame table is preserved.','',
      '## Validation against the assembly prototype','',
      f'- Prototype comparisons performed: {len(comparisons)}; pixel exact: {exact}; pixel differences: {different}.',
      f'- Exported frame status counts: `{json.dumps(data["validation_counts"],sort_keys=True)}`.','',
      '## Resident VRAM dependencies','']
    if diag:
      for f in diag:
        lines.append(f"- Frame {f['frame_id']}: status `{f['assembled_status']}`; dependencies {len(f['unresolved_dependencies'])}; candidate VRAM used: {f['candidate_vram_used']}.")
        for dep in f['unresolved_dependencies']:
          lines.append(f"  - subtable {dep['subtable']} piece {dep['piece_index']} tile {dep['tile_index']} → VRAM word ({dep['required_vram_rect']['x_word']}, {dep['required_vram_rect']['y']}); {dep['reason']}.")
    else:lines.append('- No diagnostic frames 105 or 175–182 were selected.')
    lines += ['', 'A capture supplies bytes at the known texture coordinate only. Without synchronized upload chronology, candidate images remain marked incomplete and are not counted as recovered runtime frames.','',
      '## Palette and transparency','',
      f"- Palette source: `{data['palette_source']}`. CLUT bases: normal {data['normal_clut']}, alternate arm {data['alternate_arm_clut']}; arm_type {data['arm_type']}.",
      '- Palette index zero is transparent. Raw BGR555 words and STP bits are retained in JSON; STP compositing is not applied or inferred.','',
      '## Files','',
      '- `normal_x_reconstruction.json`: frame, piece, animation, palette, source-offset and unresolved-dependency metadata.',
      '- `frames/`: complete or explicitly labeled candidate frame PNGs and per-frame JSON. No assembled PNG is written when required source bytes are missing.',
      '- `pieces/`: individually exported source-backed and accepted capture-candidate pieces.',
      '- `contacts/`: animation contact sheets; missing steps are labeled INCOMPLETE.','']
    (out/'normal_x_reconstruction_report.md').write_text('\n'.join(lines))

def validate_outputs(out:Path,data:dict)->None:
    readj(out/'normal_x_reconstruction.json')
    if any(f['rendered_complete'] and f['unresolved_dependencies'] for f in data['frames']):raise ValueError('frame marked complete despite unresolved dependencies')
    for f in data['frames']:
      if f['assembled_png']:
        path=out/f['assembled_png']
        with Image.open(path) as im:
          im.verify()
        with Image.open(path) as im:
          if im.mode!='RGBA':raise ValueError(f'{path} is not RGBA')
          if im.size!=tuple(f['assembled_dimensions']):raise ValueError(f'{path} dimensions {im.size} differ from metadata {f["assembled_dimensions"]}')
    for path in list((out/'pieces').glob('*.png'))+list((out/'contacts').glob('*.png')):
      with Image.open(path) as im:im.verify()
    for x in data['prototype_pixel_comparisons']:
      if x['status']=='pixel_difference':raise ValueError(f"prototype comparison differs: {x}")

if __name__=='__main__':main()
