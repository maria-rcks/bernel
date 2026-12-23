# Writes disks of 32 MiB with partition tables, right and broken, to a folder, and prints their names. See test/tables.sh.
import sys,struct,zlib,random,os
D=sys.argv[1]; os.makedirs(D,exist_ok=True); S=512; N=65536 # 32 MiB
def mbr(parts,sig=0x12345678,magic=0xaa55):
    b=bytearray(512); struct.pack_into('<I',b,440,sig)
    for i,(boot,kind,start,count) in enumerate(parts): b[446+i*16]=boot; b[446+i*16+4]=kind; struct.pack_into('<II',b,446+i*16+8,start&0xffffffff,count&0xffffffff)
    struct.pack_into('<H',b,510,magic); return bytes(b)
def disk(writes,n=N):
    b=bytearray(b''.join(b'sect %6d'%i+bytes(501) for i in range(n)))
    for s,d in writes: b[s*S:s*S+len(d)]=d
    return bytes(b[:n*S])
G=lambda i: bytes([i,2,3,4,5,6,7,8,9,10,11,12,13,14,15,i])
def gpt(parts,n=N,unit=1,wide=128,count=128,change=None,which='both',protect=True,raw=None,low=None,high=None):
    B=n//unit; L=unit*S; tb=-(-count*wide//L)
    t=bytearray(tb*L)
    for i,(a,z) in parts: struct.pack_into('<16s16sQQQ',t,i*wide,G(0xaf),G(i+1),a,z,0)
    if raw: raw(t)
    def head(me,other,table):
        f=dict(sig=b'EFI PART',rev=0x10000,size=92,me=me,other=other,low=low if low is not None else 2+tb,high=high if high is not None else B-2-tb,guid=G(99),table=table,count=count,wide=wide,sum=zlib.crc32(bytes(t[:count*wide])))
        if change and which in ('both','first' if me==1 else 'last'): change(f)
        h=bytearray(struct.pack('<8sIIIIQQQQ16sQIII',f['sig'],f['rev'],f['size'],0,0,f['me'],f['other'],f['low'],f['high'],f['guid'],f['table'],f['count'],f['wide'],f['sum'])).ljust(L,b'\0')
        struct.pack_into('<I',h,16,f.get('hsum',zlib.crc32(bytes(h[:min(f['size'],L)])))); return bytes(h)
    w=[(unit,head(1,B-1,2)),(2*unit,bytes(t)),((B-1-tb)*unit,bytes(t)),((B-1)*unit,head(B-1,1,B-1-tb))]
    if protect: w.insert(0,(0,mbr([(0,0xee,1,n-1)])))
    return disk(w,n)
def c(**k):
    def f(d): d.update(k)
    return f
def chain(base,links):
    # links: (place of this table relative to base, partition start relative to it, count, next relative to base or None)
    return [(base+a,mbr(([(0,0x83,p,q)] if q else [(0,0,0,0)])+([(0,5,nx,1000)] if nx is not None else []),0)) for a,p,q,nx in links]
P=[(0,(2048,10239)),(1,(10240,20479)),(4,(30720,40959))]
T={
 'empty':disk([]),'mbr':disk([(0,mbr([(0x80,0x83,2048,8192),(0,0x82,10240,4096),(0,0x83,14336,51200)]))]),
 'mbr-odd':disk([(0,mbr([(0,0x83,63,8001)]))]),'mbr-past':disk([(0,mbr([(0,0x83,2048,1<<30),(0,0x83,70000,100),(0,0x83,65535,1)]))]),
 'mbr-over':disk([(0,mbr([(0,0x83,2048,8192),(0,0x83,4096,8192),(0,0x83,0xffffffff,0xffffffff)]))]),
 'mbr-boot':disk([(0,mbr([(1,0x83,2048,8192)]))]),'mbr-magic':disk([(0,mbr([(0,0x83,2048,8192)],magic=0x55ab))]),
 'mbr-zero':disk([(0,mbr([(0,0x83,0,8192),(0,0x83,2048,0),(0,0,4096,100)]))]),
 'chain':disk([(0,mbr([(0,0x83,2048,2048),(0,5,8192,40000)]))]+chain(8192,[(0,2048,4096,8192),(8192,2048,4096,16384),(16384,2048,4096,None)])),
 'chain-circle':disk([(0,mbr([(0,5,8192,40000)]))]+chain(8192,[(0,2048,4096,8192),(8192,2048,4096,0)])),
 'chain-self':disk([(0,mbr([(0,5,8192,40000)]))]+chain(8192,[(0,0,0,0)])),
 'chain-out':disk([(0,mbr([(0,5,8192,10000)]))]+chain(8192,[(0,2048,40960,4096),(4096,2048,1000,30000),(30000,100,100,None)])),
 'chain-two':disk([(0,mbr([(0,5,8192,8192),(0,0xf,20480,8192)]))]+chain(8192,[(0,2048,1024,None)])+chain(20480,[(0,2048,1024,None)])),
 'chain-many':disk([(0,mbr([(0,5,2048,60000)]))]+chain(2048,[(i*64,8,32,(i+1)*64 if i<29 else None) for i in range(30)])),
 'chain-first':disk([(0,mbr([(0,5,0,40000)]))]),
 'gpt':gpt(P),'gpt-no-mbr':gpt(P,protect=False),'gpt-4k':gpt([(0,(256,1279)),(1,(1280,2559))],unit=8),
 'gpt-first-bad':gpt(P,change=c(hsum=1),which='first'),'gpt-last-bad':gpt(P,change=c(hsum=1),which='last'),'gpt-both-bad':gpt(P,change=c(hsum=1)),
 'gpt-table-sum':gpt(P,change=c(sum=5)),'gpt-256':gpt([(0,(2048,4095)),(2,(4096,8191))],wide=256,count=64),'gpt-wide-odd':gpt(P,change=c(wide=136)),
 'gpt-wide-0':gpt(P,change=c(wide=0)),'gpt-wide-max':gpt(P,change=c(wide=0xffffffff)),'gpt-count-max':gpt(P,change=c(count=0xffffffff)),'gpt-count-0':gpt(P,change=c(count=0)),
 'gpt-size-0':gpt(P,change=c(size=0)),'gpt-size-big':gpt(P,change=c(size=0xffffffff)),'gpt-size-513':gpt(P,change=c(size=513)),'gpt-me':gpt(P,change=c(me=7)),'gpt-table-far':gpt(P,change=c(table=1<<63)),
 'gpt-table-max':gpt(P,change=c(table=0xffffffffffffffff)),'gpt-high-far':gpt(P,change=c(high=1<<62)),'gpt-low-high':gpt(P,change=c(low=5000,high=4000)),
 'gpt-low':gpt(P,low=9000),'gpt-out':gpt([(0,(2048,1<<40)),(1,(1<<63,(1<<64)-1)),(2,(0,100)),(3,(8191,8190)),(4,(65530,65535)),(5,(20480,20480))]),
 'gpt-over':gpt([(0,(2048,8191)),(1,(4096,10239)),(2,(2048,8191))]),'gpt-20':gpt([(i,(2048+i*1024,2048+i*1024+1023)) for i in range(20)]),
 'gpt-hole':gpt([(14,(2048,4095)),(15,(4096,8191)),(127,(8192,9000))]),
 'gpt-mixed':disk([(0,mbr([(0,0x83,2048,2048),(0,0xee,1,2047)]))]+[(1,gpt(P)[512:])]),
 'gpt-small':gpt([(0,(34,34)),(1,(35,41)),(2,(42,49))]),
 'code':disk([(0,bytes(random.Random(1).randbytes(510))+b'\x55\xaa')]),
}
for k,v in T.items():
    assert len(v)==N*S,(k,len(v)); open(f'{D}/{k}','wb').write(v); print(k)
