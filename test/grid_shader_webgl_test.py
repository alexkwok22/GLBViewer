# Renders the viewer's grid shaders (extracted verbatim from main_win32.cpp)
# in real WebGL2 (headless Chromium) with the viewer's grid geometry/camera.
import re, json, sys, math
from playwright.sync_api import sync_playwright
def shaders(path):
    s=open(path,encoding='utf-8').read()
    get=lambda n: re.search(r'static const char\* '+n+r' = R"GLSL\((.*?)\)GLSL";',s,re.S).group(1)
    fix=lambda src: src.lstrip().replace('#version 330 core','#version 300 es\nprecision highp float;')
    return fix(get('kGridVert')), fix(get('kGridFrag'))
# viewer: modelRadius r, extent 2.5r, 20 divisions, groundY, camera yaw .6 pitch .35, dist fit*0.92
def scene(r=1.0):
    ext=r*2.5; step=ext*2/20; v=[]
    for i in range(21):
        p=-ext+i*step; v+= [p,0,-ext, p,0,ext, -ext,0,p, ext,0,p]
    return v
HTML='''<canvas id=c width=400 height=300></canvas><script>
function run(vs,fs,verts,r){const gl=document.getElementById('c').getContext('webgl2',{preserveDrawingBuffer:true});
function sh(t,s){const o=gl.createShader(t);gl.shaderSource(o,s);gl.compileShader(o);if(!gl.getShaderParameter(o,gl.COMPILE_STATUS))throw gl.getShaderInfoLog(o);return o}
const p=gl.createProgram();gl.attachShader(p,sh(gl.VERTEX_SHADER,vs));gl.attachShader(p,sh(gl.FRAGMENT_SHADER,fs));gl.linkProgram(p);
if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw gl.getProgramInfoLog(p);
gl.useProgram(p);const b=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(verts),gl.STATIC_DRAW);
gl.enableVertexAttribArray(0);gl.vertexAttribPointer(0,3,gl.FLOAT,false,12,0);
// camera like viewer: target (0,0.5r,0) (model centre above ground), yaw .6 pitch .35
const yaw=.6,pit=.35,dist=r/Math.tan(Math.PI/8)*0.92*1.0, t=[0,r*0.5,0];
const e=[t[0]+dist*Math.cos(pit)*Math.sin(yaw),t[1]+dist*Math.sin(pit),t[2]+dist*Math.cos(pit)*Math.cos(yaw)];
function sub(a,b){return a.map((x,i)=>x-b[i])}function nrm(a){const l=Math.hypot(...a);return a.map(x=>x/l)}
function cr(a,b){return[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]}function dt(a,b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]}
const f=nrm(sub(t,e)),s=nrm(cr(f,[0,1,0])),u=cr(s,f);
const V=[s[0],u[0],-f[0],0,s[1],u[1],-f[1],0,s[2],u[2],-f[2],0,-dt(s,e),-dt(u,e),dt(f,e),1];
const n=0.01,fa=100,a=400/300,ft=1/Math.tan(Math.PI/8);const P=[ft/a,0,0,0,0,ft,0,0,0,0,(fa+n)/(n-fa),-1,0,0,2*fa*n/(n-fa),0];
const M=new Array(16).fill(0);for(let c=0;c<4;c++)for(let rr=0;rr<4;rr++)for(let k=0;k<4;k++)M[c*4+rr]+=P[k*4+rr]*V[c*4+k];
const L=x=>gl.getUniformLocation(p,x);gl.uniformMatrix4fv(L('uMVP'),false,M);gl.uniform3f(L('uCenter'),0,0,0);gl.uniform1f(L('uRadius'),r*2.5);gl.uniform3f(L('uColor'),.55,.6,.68);
gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);gl.enable(gl.BLEND);gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
gl.drawArrays(gl.LINES,0,verts.length/3);const px=new Uint8Array(400*300*4);gl.readPixels(0,0,400,300,gl.RGBA,gl.UNSIGNED_BYTE,px);
let lit=0;for(let i=0;i<px.length;i+=4)if(px[i]+px[i+1]+px[i+2]>6)lit++;return {lit, png:document.getElementById('c').toDataURL()}}
</script>'''
res={}
with sync_playwright() as pw:
    br=pw.chromium.launch(executable_path=__import__('os').environ.get('CHROME','/opt/pw-browsers/chromium_headless_shell-1228/chrome-headless-shell-linux64/chrome-headless-shell'),args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader'])
    pg=br.new_page(); pg.set_content(HTML)
    for label,path in [('before',sys.argv[1]),('after',sys.argv[2])]:
        vs,fs=shaders(path)
        r=pg.evaluate('([vs,fs,v,r])=>run(vs,fs,v,r)',[vs,fs,scene(),1.0])
        import base64; open('grid_'+label+'.png','wb').write(base64.b64decode(r['png'].split(',')[1]))
        res[label]=r['lit']; print(label,'lit pixels =',r['lit'])
    br.close()
sys.exit(0 if res['before']==0 and res['after']>500 else 1)
