"""Prepare a separate SMNE01 rev 2 build tree. Requires Python 3.11+, no E1 disc."""
from pathlib import Path
import hashlib, json, re, shutil, sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_variant, prelink_rels, runtime_scan, unpack_game, variants, verify_variant
from variant_image import Image
REL_HASH = {
    'd_basesNP':'7f0fb0d0f91e4e82e3d01b9aee3546182fce7acfcd142e3f900dea9a5472f128',
    'd_enemiesNP':'0f3af075bb64e86abfbcdb31def285f67557814656afde8aefa1dc3016e23f87',
    'd_en_bossNP':'8c5d5649d45b461061cd6e633909b9bd8bb9b0380f45745de0cf81cf2c5ca277',
    'd_profileNP':'d6b738eb779d0b0b48f0b6d350e8955d51cbbdf0fb46ffdb621d9538c8fd67c7'
}
def check(dol, rels):
    if hashlib.sha256(dol).hexdigest()!=variants.get('E2')['main_dol_sha256']:
        raise ValueError('E2 main.dol mismatch')
    for k,h in REL_HASH.items():
        if hashlib.sha256(rels[k]).hexdigest()!=h:
            raise ValueError('E2 REL mismatch: '+k)

def copy_runtime(dst, table, variant):
    src=variants.REPO
    for sub in ('runtime','aurora-main','projects/nsmbw','Launcher'):
        shutil.copytree(src/sub,dst/sub,dirs_exist_ok=True,ignore=shutil.ignore_patterns('artifacts','__pycache__'))
    for f in ('NOTICE.md','THIRD-PARTY-NOTICES.md','LICENSE'):
        shutil.copyfile(src/f,dst/f)
    edits={}
    for r in runtime_scan.scan(src/'runtime'):
        if r['kind']=='comment-only': continue
        a=r['addr']; b=table.lookup(a)
        if a==b or a==0x80808081 or r['file'].endswith('dynamic_aspect.cpp'):continue
        if b is None:
            if a in (0x81700000,0x81800000):continue
            raise ValueError(str(r))
        edits.setdefault(r['file'],{}).setdefault(r['line']-1,{})[a]=b
    for f,lines in edits.items():
        path=dst/f
        data=path.read_text(encoding='utf8').splitlines(keepends=True)
        for i,row in lines.items():
            def replace(m):
                if re.search(r"MapMenu\w+_$",m.string[:m.start()]): return m[1]
                a=int(m[1],16)
                return gen_variant.token_target(m[1],row[a]) if a in row else m[1]
            new=re.sub(r'(?i)(?<![0-9a-f])(8[01][0-9a-f]{6})(?![0-9a-f])',replace,data[i])
            if new==data[i]: raise ValueError((f,i,row))
            data[i]=new
        path.write_text(''.join(data),encoding='utf8')
    for p in [dst/'runtime/src/game_folder.cpp',dst/'runtime/include/runtime_product.h',
              dst/'runtime/include/runtime_config.h',dst/'runtime/src/hle/storage/dvd.cpp']:
        s=p.read_text(encoding='utf8').replace('return revision == 1 ?', 'return revision == 2 ?')
        if p.name=='game_folder.cpp':
            for old,new in [('1190805, 3019336','1190884, 3019280'),('779805, 2137424','779807, 2137424'),
                            ('229984, 605552','229982, 605552'),('// USA rev 1','// USA rev 2')]:
                if s.count(old)!=1: raise ValueError('Unknown module table: '+old)
                s=s.replace(old,new)
        s=s.replace(variants.get('E1')['main_dol_sha256'],variant['main_dol_sha256'])
        s=s.replace('SMNE01 rev 1','SMNE01 rev 2').replace('SMNE01 revision 1','SMNE01 revision 2').replace('SMNE01), revision 1','SMNE01), revision 2')
        p.write_text(s,encoding='utf8')
    # Different disc revisions cannot share hashes or controller sessions.
    for name in ('netplay_session.cpp','netplay_lobby.cpp'):
        p=dst/'runtime/src/netplay'/name
        s=p.read_text(encoding='utf8')
        old='constexpr uint8_t kVersion = 2;'
        if s.count(old)!=1: raise ValueError('unexpected netplay version in '+name)
        p.write_text(s.replace(old,'constexpr uint8_t kVersion = 0x83;'),encoding='utf8')
    # A stock E1 updater would replace this custom executable.
    p=dst/'runtime/src/main.cpp'
    p.write_text(p.read_text(encoding='utf8').replace('Updater::Start();','/* E2 custom build: no E1 update */'),encoding='utf8')
    print('Remapped runtime sites:',sum(len(x) for x in edits.values()))

def main(root,dst):
    v=variants.get('E2')
    dst=dst.resolve()
    if dst.exists() and (not (dst/'.e2-build').is_file() or dst==variants.REPO):
        raise ValueError('Use a new, dedicated E2 output directory')
    dst.mkdir(parents=True,exist_ok=True)
    (dst/'.e2-build').touch()
    root=unpack_game.find_root(root)
    unpack_game.check_disc(root,v,variants.load_variants())
    dol,rels=prelink_rels.read_unpacked(root)
    check(dol,rels)
    base=variants.address_table(v)
    tg=Image(dol,rels,base)
    table=variants.address_table(v,computed=verify_variant.computed_values(v,tg))
    sda=tg.dol.sda_bases()
    init=tg.dol.init_registers()
    if sda!=(init.get(13),init.get(2)) or tg.dol.entry!=0x80004050:raise ValueError('E2 startup mismatch')
    rel,patched,layout=prelink_rels.build(dol,rels,base,e2=True)
    # Same drive-less startup as projects/nsmbw/tools/newer_prelink.py.
    # Only the temporary translation input changes, after validating the complete E2 image.
    import p1_character
    offset=p1_character.dol_location(patched,0x800C9FC8)
    if offset is None or patched[offset:offset+4]!=bytes.fromhex('4bf3c7b9'):
        raise ValueError('Unknown E2 drive initialization')
    patched=patched[:offset]+bytes.fromhex('60000000')+patched[offset+4:]
    game=dst/'inputs-E2'
    game.mkdir(exist_ok=True)
    (game/'main_patched.dol').write_bytes(patched)
    (game/'nsmbw_linked.rel').write_bytes(rel)
    (game/'nsmbw_rel_layout.json').write_text(json.dumps(layout,indent=2))
    copy_runtime(dst,table,v)
    starts,names=verify_variant.read_function_map(variants.PROJECT/'MAP.txt')
    # Use the symbolic start list and scan E2 directly. Do not claim equivalence to E1.
    lines,report=gen_variant.function_map(starts,names,{},table,tg)
    # Address-taken labels inside switch statements are not additional functions.
    # The E2 call scan must be covered by the map before using it directly.
    mapped={table(a) for a in starts}
    if None in mapped or len(mapped)!=len(starts) or any('start (call)' in row for row in report):
        raise ValueError("Incomplete E2 function mapping")
    lines=[line for line in lines if int(line[:8],16) in mapped]
    report.insert(0,f"E2: {len(lines)} mapped entries, no missing direct call targets. Pointer-only candidates excluded.")
    print(report[0])
    project=dst/'projects/nsmbw'
    (project/'MAP-E2.txt').write_text(''.join(lines),encoding='utf8')
    (dst/'E2-map.log').write_text('\n'.join(report),encoding='utf8')
    yml=(project/'recomp.yml').read_text(encoding='utf8')
    for a,b in [('0x8042F680',f'0x{sda[0]:08X}'),('0x80433080',f'0x{sda[1]:08X}'),
                ('0x807684C0',f'0x{tg.linked.base:08X}'),('../game/','inputs-E2/'),
                ('MAP.txt','MAP-E2.txt'),('rev 1','rev 2')]:
        yml=yml.replace(a,b)
    (project/'recomp-E2.yml').write_text(yml,encoding='utf8')
    print('Ready',project/'recomp-E2.yml')

if __name__=='__main__':
    main(Path(sys.argv[1]),Path(sys.argv[2]))
