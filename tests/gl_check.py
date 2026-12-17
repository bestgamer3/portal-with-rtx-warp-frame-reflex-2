# Run the computational body via GL 4.5 / software mesa in a surfaceless context.
import ctypes as C
from pathlib import Path
import numpy as np
import os
os.environ['LIBGL_ALWAYS_SOFTWARE']='1'
os.environ['EGL_PLATFORM']='surfaceless'
I=C.c_int; U=C.c_uint; P=C.c_void_p; S=C.c_char_p; F=C.c_float
egl=C.CDLL('libEGL.so.1')
gl=C.CDLL('libGL.so.1')
def f(lib,name,restype,*args):
    fn=getattr(lib,name)
    fn.restype=restype; fn.argtypes=list(args)
    return fn
def e(name,restype,*args):return f(egl,'egl'+name,restype,*args)
def g(name,restype,*args):return f(gl,'gl'+name,restype,*args)
display=e('GetDisplay',P,P)(None)
assert display and e('Initialize',I,P,P,P)(display,None,None)
assert e('BindAPI',I,U)(0x30A2)
attr=(I*5)(0x3033,1,0x3040,8,0x3038)
cfg=P(); num=I()
assert e('ChooseConfig',I,P,P,P,I,P)(display,attr,C.byref(cfg),1,C.byref(num)) and num.value
ctx=e('CreateContext',P,P,P,P,P)(display,cfg,None,None)
assert ctx and e('MakeCurrent',I,P,P,P,P)(display,None,None,ctx)
print(g('GetString',S,U)(0x1F02),g('GetString',S,U)(0x1F01))
def compile_gl(source):
    shader=g('CreateShader',U,U)(0x91b9)
    b=S(source.encode())
    g('ShaderSource',None,U,I,P,P)(shader,1,C.byref(b),None)
    g('CompileShader',None,U)(shader)
    prog=g('CreateProgram',U)()
    g('AttachShader',None,U,U)(prog,shader)
    g('LinkProgram',None,U)(prog)
    for obj,t in [(shader,'Shader'),(prog,'Program')]:
        log=C.create_string_buffer(4000)
        g('Get'+t+'InfoLog',None,U,I,P,P)(obj,4000,None,log)
        if log.value:print(log.value)
        r=I()
        g('Get'+t+'iv',None,U,U,P)(obj,0x8B81 if t=='Shader' else 0x8B82,C.byref(r))
        assert r.value
    return prog
def init(source,probe=False):
    source=source.replace('set=0,','').replace('layout(push_constant) uniform','struct').replace('} camera;','}; uniform Camera camera;')
    if probe:source=source.replace('rgba8','rgba32f').replace('imageStore(targetImage,p,scene);','imageStore(targetImage,p,vec4(q,0.0,1.0));')
    return compile_gl(source)
def setup(w,h,src=None,probe=False):
    fmt=0x8814 if probe else 0x8058
    textures=(U*2)()
    g('GenTextures',None,I,P)(2,textures)
    for i,t in enumerate(textures):
        g('BindTexture',None,U,U)(3553,t)
        for field,val in [(0x2801,9729),(0x2800,9729),(0x2802,33071),(0x2803,33071)]:
            g('TexParameteri',None,U,U,I)(3553,field,val)
        g('TexStorage2D',None,U,I,U,I,I)(3553,1,fmt,w,h)
        if i==0 and src is not None:g('TexSubImage2D',None,U,I,I,I,I,I,U,U,P)(3553,0,0,0,w,h,6408,5121,src.ctypes.data)
    g('BindImageTexture',None,U,U,I,I,I,U,U)(1,textures[1],0,0,0,0x88b9,fmt)
    return (w,h,textures,probe)
def run(prog,setup,mat):
    w,h,t,probe=setup
    g('UseProgram',None,U)(prog)
    for i in range(3):
        j=g('GetUniformLocation',I,U,S)(prog,('camera.r%d'%i).encode())
        assert j>=0
        g('Uniform4f',None,I,F,F,F,F)(j,*mat[i],0)
    g('BindTexture',None,U,U)(3553,t[0])
    g('DispatchCompute',None,U,U,U)((w+7)//8,(h+7)//8,1)
    g('MemoryBarrier',None,U)(0xFFFFFFFF)
    g('BindTexture',None,U,U)(3553,t[1])
    out=np.empty((h,w,4),dtype=np.float32 if probe else np.uint8)
    g('GetTexImage',None,U,I,U,U,P)(3553,0,6408,5126 if probe else 5121,out.ctypes.data)
    assert g('GetError',U)()==0
    return out
def homography(yaw,pitch,hfov=92,aspect=1360/768,roll=0):
    u,v,z=np.radians([yaw,pitch,roll])
    x,y,r=np.cos([u,v,z]); a,b,s=np.sin([u,v,z])
    R=np.array([[x,0,a],[0,1,0],[-a,0,x]])@np.array([[1,0,0],[0,y,-b],[0,b,y]])@np.array([[r,-s,0],[s,r,0],[0,0,1]])
    fx=1/np.tan(np.radians(hfov)*0.5)
    D=np.diag([fx,fx*aspect,1.0])
    return D@R@np.linalg.inv(D)

def run42(prog,t,mat,scale=1.,hud=False):
    w,h,tx,probe=t;g('UseProgram',None,U)(prog)
    for i in range(3):
        j=g('GetUniformLocation',I,U,S)(prog,('camera.r%d'%i).encode());assert j>=0
        g('Uniform4f',None,I,F,F,F,F)(j,*mat[i],float(hud) if i==0 else 42. if i==1 else scale)
    g('BindImageTexture',None,U,U,I,I,I,U,U)(1,tx[1],0,0,0,0x88b9,0x8814 if probe else 0x8058)
    g('BindTexture',None,U,U)(3553,tx[0])
    g('DispatchCompute',None,U,U,U)((w+7)//8,(h+7)//8,1)
    g('MemoryBarrier',None,U)(0xFFFFFFFF)
    g('BindTexture',None,U,U)(3553,tx[1])
    out=np.empty((h,w,4),dtype=np.float32 if probe else np.uint8)
    g('GetTexImage',None,U,I,U,U,P)(3553,0,6408,5126 if probe else 5121,out.ctypes.data)
    assert g('GetError',U)()==0
    return out
