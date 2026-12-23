/* Draws the HeadWay bust with plain WebGL2: thin contour lines on a pale form, the electronics in blue.
   const b = await Bust(canvas, 'bust.bin');  b.draw({yaw, pitch, roll, view, tilt, zoom, x, y}) — angles in degrees.
   Motion: ex lifts the headband and the electronics off the head, wave is the radius of a ripple that starts at the sensor,
   rev is the height up to which the form is drawn, dots draws the points instead (form 0 scattered … 1 in place), dark swaps ink and paper.
   b.at([x,y,z]) gives the canvas position (0…1) of a point of the model as last drawn; part 1 sensor, 2 board, 3 band. */
async function Bust(canvas,url,opt={}){
  const gl=canvas.getContext('webgl2',{antialias:true,alpha:true,premultipliedAlpha:true,preserveDrawingBuffer:!!opt.keep});
  if(!gl)throw new Error('no webgl2');
  const res=await fetch(url);if(!res.ok)throw new Error('mesh '+res.status);
  const buf=await res.arrayBuffer(),[nv,ni]=new Uint32Array(buf,0,2);
  const oP=8,oN=oP+nv*6,oK=oN+nv*3,oI=Math.ceil((oK+nv)/4)*4;
  const VS=`#version 300 es
  layout(location=0)in vec3 p;layout(location=1)in vec3 n;layout(location=2)in float k;uniform vec3 h;uniform vec2 v;uniform vec4 f;uniform float asp;uniform vec4 m;uniform vec3 g;
  out vec3 vn;out vec3 op;out float vk;out float da;
  float hs(float a){return fract(sin(a*12.9898)*43758.5453);}
  mat3 X(float a){float c=cos(a),s=sin(a);return mat3(1,0,0,0,c,s,0,-s,c);}
  mat3 Y(float a){float c=cos(a),s=sin(a);return mat3(c,0,-s,0,1,0,s,0,c);}
  mat3 Z(float a){float c=cos(a),s=sin(a);return mat3(c,s,0,-s,c,0,0,0,1);}
  void main(){vec3 q=p*3.2767;op=q;vk=k;da=1.;
    if(k<.5&&m.z>0.){float e=(distance(q,vec3(0,1.28,-.1))-m.y)/.16;q+=n*.05*m.z*exp(-e*e);}
    if(k>1.5)q+=mix(vec3(0,.95,0),vec3(.62,.72,0),smoothstep(.12,.42,op.x))*m.x;else if(k>.5)q.y+=.42*m.x;
    float w=smoothstep(-1.65,-.75,q.y);vec3 piv=vec3(0,-1.05,-.25);
    float i=float(gl_VertexID),lo=clamp((1.-g.x)*1.7-(op.y+2.6)*.18,0.,1.);if(g.z>0.){lo=lo*lo*(3.-2.*lo);
      q+=(vec3(hs(i),hs(i+.37),hs(i+.71))-.5)*vec3(7,5,5)*lo;q=Y(lo*(1.5+hs(i+.2)*2.))*q;da=mix(.85,.3,lo);gl_PointSize=g.z*mix(.8,1.5,hs(i+.9));}
    mat3 R=Y(h.x*w)*Z(-h.z*w)*X(h.y*w);q=R*(q-piv)+piv;
    mat3 V=X(v.y)*Y(v.x);vn=V*R*n;q=V*(q-vec3(0,f.y,0));q.x+=f.x;
    float d=9.-q.z;gl_Position=vec4(q.x*f.z*9./asp,q.y*f.z*9.,(q.z*-.2)*d,d);}`;
  const FS=`#version 300 es
  precision highp float;in vec3 vn;in vec3 op;in float vk;in float da;out vec4 o;uniform vec3 ink,paper,acc,band;uniform float dens;uniform vec4 m;uniform vec3 g;
  void main(){
    if(g.z>0.){float a=(1.-smoothstep(.3,.5,length(gl_PointCoord-.5)))*da*g.y*smoothstep(-2.5,-1.7,op.y);o=vec4((vk>1.5?acc:ink)*a,a);return;}
    if(vk<1.5&&op.y>m.w)discard;
    vec3 n=normalize(vn);float l=clamp(dot(n,normalize(vec3(-.45,.75,.6)))*.5+.5,0.,1.);vec3 c;
    if(vk<.5){float y=op.y*dens,w=fwidth(y);float g=abs(fract(y)-.5);
      float t=mix(.75,1.5,1.-l);float a=(1.-smoothstep(t*w*.5,t*w*.5+w*.9,.5-g))*mix(.4,.9,1.-l);a*=1.-smoothstep(.55,1.1,w);
      c=mix(paper,paper*.86,smoothstep(.75,.1,l));
      float dd=(distance(op,vec3(0,1.28,-.1))-m.y)/.2,wv=exp(-dd*dd)*m.z,sc=1.-smoothstep(0.,.09,m.w-op.y);
      c=mix(c,mix(ink,acc,min(1.,wv*1.4)),max(a,wv*.28));c=mix(c,acc,sc);
      float e=1.-smoothstep(.0,.26,abs(n.z));c=mix(c,ink,e*.35);
      float fade=smoothstep(-2.4,-1.75,op.y);o=vec4(c,1)*fade;return;}
    if(vk<1.5)c=mix(band*.75,band+.22,pow(l,2.2));
    else{c=mix(acc*.62,acc*1.08,smoothstep(.25,.85,l));
      if(g.x>1.){float w=smoothstep(.13,.16,op.x)*(1.-smoothstep(.36,.42,op.x)),t=fract(op.x*7.-g.x*1.4);c=mix(c,vec3(1),w*smoothstep(.55,.9,t));}}
    o=vec4(c,1);}`;
  const sh=(t,s)=>{const x=gl.createShader(t);gl.shaderSource(x,s);gl.compileShader(x);if(!gl.getShaderParameter(x,gl.COMPILE_STATUS))throw new Error(gl.getShaderInfoLog(x));return x};
  const P=gl.createProgram();gl.attachShader(P,sh(gl.VERTEX_SHADER,VS));gl.attachShader(P,sh(gl.FRAGMENT_SHADER,FS));gl.linkProgram(P);gl.useProgram(P);
  const at=(l,data,size,type,norm)=>{gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,data,gl.STATIC_DRAW);gl.enableVertexAttribArray(l);gl.vertexAttribPointer(l,size,type,norm,0,0)};
  at(0,new Int16Array(buf,oP,nv*3),3,gl.SHORT,true);at(1,new Int8Array(buf,oN,nv*3),3,gl.BYTE,true);at(2,new Uint8Array(buf,oK,nv),1,gl.UNSIGNED_BYTE,false);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint16Array(buf,oI,ni),gl.STATIC_DRAW);
  gl.enable(gl.DEPTH_TEST);const U=n=>gl.getUniformLocation(P,n),u={h:U('h'),v:U('v'),f:U('f'),asp:U('asp'),ink:U('ink'),paper:U('paper'),acc:U('acc'),dens:U('dens'),m:U('m'),g:U('g'),band:U('band')};
  const hex=s=>[1,3,5].map(i=>parseInt(s.slice(i,i+2),16)/255),R=Math.PI/180;
  const INK=hex(opt.ink||'#1b1c1e'),PAPER=hex(opt.paper||'#fbfbf9'),ACC=hex(opt.accent||'#2447ff'),D_INK=hex('#e9e9e4'),D_PAPER=hex('#222327'),D_BAND=hex('#55575d'),D_ACC=hex('#5b77ff');
  const mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*t);let S={},A=1;
  gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
  return {draw(s={}){S=s;
    const d=Math.min(opt.dpr||devicePixelRatio||1,opt.dpr||2),W=Math.round(canvas.clientWidth*d),H=Math.round(canvas.clientHeight*d);
    if(!W||!H)return;if(canvas.width!==W||canvas.height!==H){canvas.width=W;canvas.height=H}
    A=W/H;const k=s.dark||0;gl.uniform3fv(u.ink,mix(INK,D_INK,k));gl.uniform3fv(u.paper,mix(PAPER,D_PAPER,k));gl.uniform3fv(u.band,mix(INK,D_BAND,k));gl.uniform3fv(u.acc,mix(ACC,D_ACC,k));
    gl.uniform4f(u.m,s.ex||0,s.wave||0,s.waveAmp||0,s.rev??9);
    gl.viewport(0,0,W,H);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
    gl.uniform3f(u.h,(s.yaw||0)*R,(s.pitch||0)*R,(s.roll||0)*R);gl.uniform2f(u.v,(s.view||0)*R,(s.tilt||0)*R);
    gl.uniform4f(u.f,s.x||0,s.y??-.5,s.zoom||.5,0);gl.uniform1f(u.asp,W/H);gl.uniform1f(u.dens,s.dens||19);
    if(!s.dotsOnly){gl.depthMask(true);gl.uniform3f(u.g,1+(s.pulse||0),1,0);gl.drawElements(gl.TRIANGLES,ni,gl.UNSIGNED_SHORT,0)}
    if(s.dots>0){gl.depthMask(false);gl.uniform3f(u.g,s.form??1,s.dots,(opt.dot||2)*d);gl.drawArrays(gl.POINTS,0,nv);gl.depthMask(true)}},
  at(p,part){const s=S,e=s.ex||0,r=(v,a,i,j)=>{const c=Math.cos(a),n=Math.sin(a),w=[...v];w[i]=v[i]*c-v[j]*n;w[j]=v[i]*n+v[j]*c;return w};
    let q=[p[0]+(part===2?.62*e:0),p[1]+(part===1?.95*e:part===2?.72*e:part===3?.42*e:0),p[2]];const V=[0,-1.05,-.25];
    q=q.map((v,i)=>v-V[i]);q=r(q,(s.pitch||0)*R,1,2);q=r(q,-(s.roll||0)*R,0,1);q=r(q,(s.yaw||0)*R,2,0);q=q.map((v,i)=>v+V[i]);
    q[1]-=s.y??-.5;q=r(q,(s.view||0)*R,2,0);q=r(q,(s.tilt||0)*R,1,2);q[0]+=s.x||0;const z=(s.zoom||.5)*9/(9-q[2]);
    return[.5+q[0]*z/A/2,.5-q[1]*z/2]}}
}
