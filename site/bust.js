/* Draws the HeadWay bust with plain WebGL2: thin contour lines on a pale form, the electronics in blue.
   const b = await Bust(canvas, 'bust.bin');  b.draw({yaw, pitch, roll, view, tilt, zoom, x, y}) — angles in degrees. */
async function Bust(canvas,url,opt={}){
  const gl=canvas.getContext('webgl2',{antialias:true,alpha:true,premultipliedAlpha:true,preserveDrawingBuffer:!!opt.keep});
  if(!gl)throw new Error('no webgl2');
  const res=await fetch(url);if(!res.ok)throw new Error('mesh '+res.status);
  const buf=await res.arrayBuffer(),[nv,ni]=new Uint32Array(buf,0,2);
  const oP=8,oN=oP+nv*6,oK=oN+nv*3,oI=Math.ceil((oK+nv)/4)*4;
  const VS=`#version 300 es
  in vec3 p;in vec3 n;in float k;uniform vec3 h;uniform vec2 v;uniform vec4 f;uniform float asp;
  out vec3 vn;out vec3 op;out float vk;
  mat3 X(float a){float c=cos(a),s=sin(a);return mat3(1,0,0,0,c,s,0,-s,c);}
  mat3 Y(float a){float c=cos(a),s=sin(a);return mat3(c,0,-s,0,1,0,s,0,c);}
  mat3 Z(float a){float c=cos(a),s=sin(a);return mat3(c,s,0,-s,c,0,0,0,1);}
  void main(){vec3 q=p*3.2767;op=q;vk=k;
    float w=smoothstep(-1.65,-.75,q.y);vec3 piv=vec3(0,-1.05,-.25);
    mat3 R=Y(h.x*w)*Z(-h.z*w)*X(h.y*w);q=R*(q-piv)+piv;
    mat3 V=X(v.y)*Y(v.x);vn=V*R*n;q=V*(q-vec3(0,f.y,0));q.x+=f.x;
    float d=9.-q.z;gl_Position=vec4(q.x*f.z*9./asp,q.y*f.z*9.,(q.z*-.2)*d,d);}`;
  const FS=`#version 300 es
  precision highp float;in vec3 vn;in vec3 op;in float vk;out vec4 o;uniform vec3 ink,paper,acc;uniform float dens;
  void main(){vec3 n=normalize(vn);float l=clamp(dot(n,normalize(vec3(-.45,.75,.6)))*.5+.5,0.,1.);vec3 c;
    if(vk<.5){float y=op.y*dens,w=fwidth(y);float g=abs(fract(y)-.5);
      float t=mix(.75,1.5,1.-l);float a=(1.-smoothstep(t*w*.5,t*w*.5+w*.9,.5-g))*mix(.4,.9,1.-l);a*=1.-smoothstep(.55,1.1,w);
      c=mix(paper,paper*.86,smoothstep(.75,.1,l));c=mix(c,ink,a);
      float e=1.-smoothstep(.0,.26,abs(n.z));c=mix(c,ink,e*.35);
      float fade=smoothstep(-2.4,-1.75,op.y);o=vec4(c,1)*fade;return;}
    if(vk<1.5)c=mix(ink*.75,ink*1.0+.22,pow(l,2.2));
    else c=mix(acc*.62,acc*1.08,smoothstep(.25,.85,l));
    o=vec4(c,1);}`;
  const sh=(t,s)=>{const x=gl.createShader(t);gl.shaderSource(x,s);gl.compileShader(x);if(!gl.getShaderParameter(x,gl.COMPILE_STATUS))throw new Error(gl.getShaderInfoLog(x));return x};
  const P=gl.createProgram();gl.attachShader(P,sh(gl.VERTEX_SHADER,VS));gl.attachShader(P,sh(gl.FRAGMENT_SHADER,FS));gl.linkProgram(P);gl.useProgram(P);
  const at=(name,data,size,type,norm)=>{gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,data,gl.STATIC_DRAW);const l=gl.getAttribLocation(P,name);gl.enableVertexAttribArray(l);gl.vertexAttribPointer(l,size,type,norm,0,0)};
  at('p',new Int16Array(buf,oP,nv*3),3,gl.SHORT,true);at('n',new Int8Array(buf,oN,nv*3),3,gl.BYTE,true);at('k',new Uint8Array(buf,oK,nv),1,gl.UNSIGNED_BYTE,false);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint16Array(buf,oI,ni),gl.STATIC_DRAW);
  gl.enable(gl.DEPTH_TEST);const U=n=>gl.getUniformLocation(P,n),u={h:U('h'),v:U('v'),f:U('f'),asp:U('asp'),ink:U('ink'),paper:U('paper'),acc:U('acc'),dens:U('dens')};
  const hex=s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)/255),R=Math.PI/180;
  gl.uniform3fv(u.ink,hex(opt.ink||'#1b1c1e'));gl.uniform3fv(u.paper,hex(opt.paper||'#fbfbf9'));gl.uniform3fv(u.acc,hex(opt.accent||'#2447ff'));
  return {draw(s={}){
    const d=Math.min(opt.dpr||devicePixelRatio||1,opt.dpr||2),W=Math.round(canvas.clientWidth*d),H=Math.round(canvas.clientHeight*d);
    if(!W||!H)return;if(canvas.width!==W||canvas.height!==H){canvas.width=W;canvas.height=H}
    gl.viewport(0,0,W,H);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
    gl.uniform3f(u.h,(s.yaw||0)*R,(s.pitch||0)*R,(s.roll||0)*R);gl.uniform2f(u.v,(s.view||0)*R,(s.tilt||0)*R);
    gl.uniform4f(u.f,s.x||0,s.y??-.5,s.zoom||.5,0);gl.uniform1f(u.asp,W/H);gl.uniform1f(u.dens,s.dens||19);
    gl.drawElements(gl.TRIANGLES,ni,gl.UNSIGNED_SHORT,0)}}
}
