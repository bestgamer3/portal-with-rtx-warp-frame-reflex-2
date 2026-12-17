import ctypes as c
from pathlib import Path
import struct
lib=c.CDLL('libshaderc.so.1')
P=c.c_void_p; S=c.c_char_p; N=c.c_size_t; I=c.c_int
def fn(name,ret,*args):
    f=getattr(lib,'shaderc_'+name); f.restype=ret; f.argtypes=list(args); return f
def compile_file(src):
    comp=fn('compiler_initialize',P)()
    opt=fn('compile_options_initialize',P)()
    fn('compile_options_set_target_env',None,P,I,I)(opt,0,(1<<22)|(1<<12))
    fn('compile_options_set_optimization_level',None,P,I)(opt,2)
    b=src.read_bytes()
    r=fn('compile_into_spv',P,P,S,N,I,S,S,P)(comp,b,len(b),2,src.name.encode(),b'main',opt)
    assert r
    res=fn('result_get_compilation_status',I,P)(r)
    msg=fn('result_get_error_message',S,P)(r)
    if msg: print(msg.decode())
    if res:raise RuntimeError(res)
    sz=fn('result_get_length',N,P)(r)
    blob=c.string_at(fn('result_get_bytes',P,P)(r),sz)
    print(src,sz,hex(struct.unpack_from('<I',blob,4)[0]))
    assert blob[:4]==b'\x03\x02#\x07'
    src.with_suffix('.spv').write_bytes(blob)
    fn('result_release',None,P)(r)
    fn('compile_options_release',None,P)(opt)
    fn('compiler_release',None,P)(comp)

if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description='Compile a copy of a GLSL shader using libshaderc.')
    parser.add_argument('source', type=Path)
    args = parser.parse_args()
    if args.source.with_suffix('.spv').exists():
        parser.error('Output already exists. Copy the .comp to a scratch folder first.')
    compile_file(args.source)
