import os,ctypes as C,pathlib
os.environ['EGL_PLATFORM']='surfaceless'
os.environ['LIBGL_ALWAYS_SOFTWARE']='1'
E=C.CDLL('libEGL.so.1');G=C.CDLL('libGLESv2.so.2')
def fn(lib,name,restype,*argtypes):
 f=getattr(lib,name);f.restype=restype;f.argtypes=argtypes;return f
p=C.c_void_p;i=C.c_int;u=C.c_uint;cp=C.c_char_p
d=fn(E,'eglGetDisplay',p,p)(None);major=i();minor=i()
assert fn(E,'eglInitialize',u,p,C.POINTER(i),C.POINTER(i))(d,C.byref(major),C.byref(minor))
assert fn(E,'eglBindAPI',u,u)(0x30a0)
attrs=(i*9)(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3038)
cfg=p();n=i();assert fn(E,'eglChooseConfig',u,p,C.POINTER(i),C.POINTER(p),i,C.POINTER(i))(d,attrs,C.byref(cfg),1,C.byref(n)) and n.value
ca=(i*3)(0x3098,3,0x3038);ctx=fn(E,'eglCreateContext',p,p,p,p,C.POINTER(i))(d,cfg,None,ca);assert ctx
sa=(i*5)(0x3057,176,0x3056,208,0x3038);surf=fn(E,'eglCreatePbufferSurface',p,p,p,C.POINTER(i))(d,cfg,sa);assert surf
assert fn(E,'eglMakeCurrent',u,p,p,p,p)(d,surf,surf,ctx)
print(fn(G,'glGetString',cp,u)(0x1f02))
base=pathlib.Path('upstream/src/emu/drivers/resources/gles')
header=pathlib.Path('upstream/src/emu/drivers/src/graphics/backend/ogl/nx_builtin_shaders.h').read_text()
shaders={}
for f in sorted(base.iterdir())+[base.parent/"upscale"/n for n in ("2xBR.frag","nx-sharpen.frag","nx-lcd.frag")]:
 if f.suffix not in ('.vert','.frag'):continue
 data=f.read_bytes();assert data.decode() in header
 if f.parent.name=="upscale":data=b"#version 300 es\n"+data
 shader=fn(G,'glCreateShader',u,u)(0x8b31 if f.suffix=='.vert' else 0x8b30)
 s=cp(data);length=i(len(data))
 fn(G,'glShaderSource',None,u,i,C.POINTER(cp),C.POINTER(i))(shader,1,C.byref(s),C.byref(length))
 fn(G,'glCompileShader',None,u)(shader);v=i();fn(G,'glGetShaderiv',None,u,u,C.POINTER(i))(shader,0x8b81,C.byref(v))
 log=C.create_string_buffer(4096);fn(G,'glGetShaderInfoLog',None,u,i,C.POINTER(i),p)(shader,len(log),None,log)
 assert v.value,(f.name,log.value)
 print('compiled',f.name,len(data));shaders[f.name]=shader
for v,f in [('sprite_norm.vert','sprite_norm.frag'),('sprite_norm.vert','sprite_mask.frag'),('sprite_norm.vert','sprite_upscaled.frag'),('brush.vert','brush.frag'),('pen.vert','pen.frag'),('sprite_norm.vert','2xBR.frag'),('sprite_norm.vert','nx-sharpen.frag'),('sprite_norm.vert','nx-lcd.frag')]:
 prog=fn(G,'glCreateProgram',u)()
 for s in (v,f):fn(G,'glAttachShader',None,u,u)(prog,shaders[s])
 fn(G,'glLinkProgram',None,u)(prog);status=i();fn(G,'glGetProgramiv',None,u,u,C.POINTER(i))(prog,0x8b82,C.byref(status))
 log=C.create_string_buffer(4096);fn(G,'glGetProgramInfoLog',None,u,i,C.POINTER(i),p)(prog,len(log),None,log)
 assert status.value,(v,f,log.value)
 print('linked',v,f)
print('11/11 shaders, 8/8 programs: PASS')
