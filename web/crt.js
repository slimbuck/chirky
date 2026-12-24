// WebGL 2 presentation for the RGBerry's progressive RGB signal. The game and
// console still render exactly once, at native resolution, in their own FBO.
// Tier 2 adds broad glass diffusion. Tier 1 retains the gun and near bloom.
// Tier 0 is a single pass for devices struggling to meet the 60 Hz budget.
function crtQuality(){
  let scale=0,tier=0,elapsed=0,late=0,stable=0,hold=0;
  function resetWindow(){elapsed=late=stable=0;}
  return function sample(size,mobile,ms){
    if(size!==scale){
      scale=size;
      tier=mobile || size>=8?1:2;
      hold=0;
      resetWindow();
    }
    // Ignore startup, tab suspension and other long gaps. Count time missed,
    // not frames, so 90/120 Hz panels do not get a different quality budget.
    if(ms<=0 || ms>250){resetWindow();return tier;}
    elapsed+=ms;
    if(ms>21)late+=ms;
    hold=Math.max(0,hold-ms);
    if(elapsed>=1500){
      if(late>elapsed*0.22 && tier>0){
        tier--;hold=20000;stable=0;
      }else if(late<elapsed*0.025 && tier<2){
        stable+=elapsed;
        if(stable>=9000 && !hold){tier++;stable=0;}
      }else stable=0;
      elapsed=late=0;
    }
    return tier;
  };
}

function createCRT(gl,{width,height}){
  // The host owns the native framebuffer name used by the GPU service.
  const nativeFrame=gl.getParameter(gl.FRAMEBUFFER_BINDING);
  if(!nativeFrame)throw Error("Cannot allocate CRT scene framebuffer");
  const vertex=`
    attribute vec2 position;
    void main(){gl_Position=vec4(position,0.0,1.0);}
  `;
  const common=`
    precision highp float;
    uniform sampler2D image;
    uniform vec2 texel;
    uniform float scale;
    uniform float grille;
    // provision/rgbberry-config.txt specifies rgb666-padhi. Keep the six
    // high bits independently on each wire, with no composite cross-colour.
    vec3 rgb666(vec3 v){return floor(v*63.75+0.001)/63.0;}
    vec3 square(vec3 v){return v*v;}
  `;
  // Store sqrt(radiance) between passes. This keeps near-black gradients
  // usable on mobile RGBA8 targets without requiring floating-point textures.
  const phosphor=`
    uniform sampler2D previous;
    uniform vec3 residual;
    void main(){
      vec2 uv=gl_FragCoord.xy*texel;
      vec3 drive=rgb666(texture2D(image,uv).rgb);
      // Offset power law, normalised at black and white.
      vec3 emission=pow((drive+0.05)/1.05,vec3(2.4));
      emission=max((emission-0.000671)/0.999329,vec3(0));
      vec3 old=square(texture2D(previous,uv).rgb);
      // Fast attack, short channel-dependent tails on falling edges only.
      vec3 light=emission+max(old-emission,vec3(0))*residual;
      gl_FragColor=vec4(sqrt(light),1.0);
    }
  `;
  // Separable 9-tap Gaussian. A second, wider convolution of the first
  // produces a dim diffuse halo, distinct from the bright core of a line.
  const diffusion=`
    uniform vec2 axis;
    vec3 readLight(vec2 uv){return square(texture2D(image,uv).rgb);}
    vec3 pair(vec2 p,vec2 d){return readLight(p-d)+readLight(p+d);}
    void main(){
      vec2 p=gl_FragCoord.xy*texel;
      vec3 light=0.227027*readLight(p)
        +0.194595*pair(p,axis)+0.121622*pair(p,axis*2.0)
        +0.054054*pair(p,axis*3.0)+0.016216*pair(p,axis*4.0);
      gl_FragColor=vec4(sqrt(light),1.0);
    }
  `;
  // Reconstruct the continuous horizontal RGB signal once per scanline at
  // four samples per native pixel. The final pass only needs vertical taps.
  const horizontal=`
    vec3 spot(vec3 offset,float falloff){return exp2(-falloff*offset*offset);}
    void main(){
      vec2 p=gl_FragCoord.xy*vec2(0.25,1.0);
      float f=fract(p.x-0.5);
      vec2 base=(p-vec2(f,0))*texel;
      vec2 edge=2.0*p*texel-1.0;
      float radius=dot(edge,edge)*0.5;
      // Slight loss of focus and opposing gun offsets towards the corners.
      vec3 phase=f+vec3(-1,0,1)*edge.x*(0.018+0.055*radius);
      float focus=mix(3.6,4.45,grille)/(1.0+0.20*radius);
      vec3 a=spot(phase+1.0,focus), b=spot(phase,focus);
      vec3 c=spot(phase-1.0,focus), d=spot(phase-2.0,focus);
      vec2 dx=vec2(texel.x,0);
      vec3 l=texture2D(image,base-dx).rgb, m=texture2D(image,base).rgb;
      vec3 n=texture2D(image,base+dx).rgb, r=texture2D(image,base+dx*2.0).rgb;
      vec3 norm=1.0/(a+b+c+d);
      // Video bandwidth acts on the signal, optical focus on emitted light.
      vec3 signal=(a*l+b*m+c*n+d*r)*norm;
      vec3 light=(a*square(l)+b*square(m)+c*square(n)+d*square(r))*norm;
      gl_FragColor=vec4(sqrt(mix(square(signal),light,0.54)),1.0);
    }
  `;
  const glass=`
    // Ferguson RAW close-ups: ~1.52 RGB groups per source column and
    // ~1.67 staggered slots per scanline. Use the measured fundamental,
    // suppressing harmonics that would alias on the output pixel grid.
    vec3 maskGain(){
      if(scale<3.0)return vec3(1);
      vec2 p=gl_FragCoord.xy;
      if(grille>0.5 || scale<4.0){
        // At 3x only a faint, grid-locked RGB triad is resolvable.
        float pitch=max(1.0,floor(scale/3.0));
        float column=mod(floor(p.x/pitch),3.0);
        vec3 rgb=1.0-step(vec3(0.5),abs(vec3(0,1,2)-column));
        return 1.0+(rgb-1.0/3.0)*mix(0.14,0.335,smoothstep(3.0,5.0,scale));
      }
      vec2 freq=vec2(1.52,1.67)/scale;
      vec2 phase=6.2831853*p*freq;
      // A box pixel integrates a sinusoid with gain sin(pi*f)/(pi*f).
      vec2 footprint=3.14159265*freq;
      vec2 gain=sin(footprint)/footprint;
      float contrast=gain.x*mix(0.20,0.49,smoothstep(4.0,9.0,scale));
      vec3 stripes=cos(phase.x-vec3(0,2.0943951,4.1887902));
      // Adjacent groups are displaced by half a slot height. Introduce
      // the cross term gradually once both axes can resolve the bridges.
      float slots=cos(phase.x*0.5)*cos(phase.y);
      float bridge=0.22*gain.y*smoothstep(3.5,7.0,scale);
      return (1.0+contrast*stripes)*(1.0-bridge*slots);
    }
    vec3 present(vec3 light,vec2 edge){
      // Flat faceplate. Keep the safe area intact and attenuate only light.
      vec2 e=edge*edge;
      light*=1.08*(1.0-0.065*dot(e,e));
      // A soft highlight shoulder leaves headroom for bright beam centres.
      vec3 excess=max(light-0.82,vec3(0));
      light=min(light,vec3(0.82))+excess/(1.0+excess/0.18);
      vec3 high=1.055*pow(light,vec3(1.0/2.4))-0.055;
      return mix(12.92*light,high,step(vec3(0.0031308),light));
    }
  `;
  const display=glass+`
    uniform sampler2D bloom;
    uniform sampler2D halo;
    uniform float wide;
    // Area-normalised beams, not a dark overlay. Approximate integration
    // over one physical pixel by adding the variance of its box footprint.
    vec3 sweep(vec2 uv,float distance,float radius){
      vec3 drive=texture2D(image,uv).rgb;
      // Dark-field modulation in the Ferguson reference corresponds to
      // a Gaussian width near 0.28 rows, rising to ~0.41 on bright text.
      vec3 sigma=mix(0.266,0.259,grille)+0.018*radius+mix(0.142,0.122,grille)*drive;
      vec3 inv=inversesqrt(square(sigma)+1.0/(12.0*scale*scale));
      vec3 z=distance*inv;
      return square(drive)*0.39894228*inv*exp2(-0.72134752*z*z);
    }
    void main(){
      vec2 p=gl_FragCoord.xy/scale;
      vec2 uv=p*texel,edge=2.0*uv-1.0;
      float radius=dot(edge,edge)*0.5;
      // At 2x the two symmetric samples would be identical. A small fixed
      // phase shift resolves the beam without alternating fields or shimmer.
      float y=p.y+0.11*(1.0-step(2.5,scale));
      float d=fract(y)-0.5;
      vec2 centre=vec2(uv.x,(floor(y)+0.5)*texel.y),dy=vec2(0,texel.y);
      vec3 core=sweep(centre-dy,d+1.0,radius)+sweep(centre,d,radius)
               +sweep(centre+dy,d-1.0,radius);
      vec3 nearLight=square(texture2D(bloom,uv).rgb);
      vec3 farLight=square(texture2D(halo,uv).rgb);
      vec3 light=core*maskGain()*0.94+nearLight*(0.06-wide)+farLight*wide;
      gl_FragColor=vec4(present(light,edge),1.0);
    }
  `;
  const fast=glass+`
    void main(){
      vec2 p=gl_FragCoord.xy/scale,uv=p*texel;
      vec2 f=fract(p-0.5);
      // Preserve the difference in focus even on a 2x screen with no mask.
      vec2 focus=mix(vec2(0.02,0.08),vec2(0.09,0.15),grille);
      vec2 samplePos=p-f+smoothstep(focus,1.0-focus,f);
      vec3 voltage=rgb666(texture2D(image,samplePos*texel).rgb);
      float phase=f.y+0.25*(1.0-step(2.5,scale));
      float amplitude=mix(0.15,0.29,step(2.5,scale))*(1.0+0.18*grille);
      vec3 beam=1.0+amplitude*(1.0-0.55*voltage)*cos(6.2831853*phase);
      vec3 light=pow(voltage,vec3(2.2))*beam*maskGain();
      gl_FragColor=vec4(present(light,uv*2.0-1.0),1.0);
    }
  `;

  const resources=[];
  function own(value,release){
    if(!value)throw Error("CRT resource allocation failed");
    resources.push(()=>release.call(gl,value));
    return value;
  }
  function destroy(from=0){
    while(resources.length>from)resources.pop()();
  }
  function program(source,uniforms=[]){
    const id=own(gl.createProgram(),gl.deleteProgram);
    function attach(type,code){
      const shader=gl.createShader(type);
      if(!shader)throw Error("Cannot allocate CRT shader");
      try{
        gl.shaderSource(shader,code);gl.compileShader(shader);
        if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(id,shader);
      }finally{gl.deleteShader(shader);}
    }
    attach(gl.VERTEX_SHADER,vertex);attach(gl.FRAGMENT_SHADER,common+source);
    gl.bindAttribLocation(id,0,"position");gl.linkProgram(id);
    if(!gl.getProgramParameter(id,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(id));
    gl.useProgram(id);
    const pass={id};
    for(const name of ["texel","scale","grille",...uniforms])pass[name]=gl.getUniformLocation(id,name);
    gl.uniform2f(pass.texel,1/width,1/height);
    for(const [name,unit] of [["image",0],["previous",1],["bloom",1],["halo",2]])
      gl.uniform1i(gl.getUniformLocation(id,name),unit);
    return pass;
  }
  function target(w=width,depth=false){
    const texture=own(gl.createTexture(),gl.deleteTexture);
    gl.bindTexture(gl.TEXTURE_2D,texture);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,w,height,0,gl.RGBA,gl.UNSIGNED_BYTE,null);
    const frame=depth?nativeFrame:own(gl.createFramebuffer(),gl.deleteFramebuffer);
    gl.bindFramebuffer(gl.FRAMEBUFFER,frame);
    gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
    if(depth){
      const buffer=own(gl.createRenderbuffer(),gl.deleteRenderbuffer);
      gl.bindRenderbuffer(gl.RENDERBUFFER,buffer);
      gl.renderbufferStorage(gl.RENDERBUFFER,gl.DEPTH_COMPONENT24,w,height);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.RENDERBUFFER,buffer);
    }
    if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)
      throw Error("Incomplete CRT framebuffer");
    return {frame,texture,w};
  }
  function bind(unit,input){
    gl.activeTexture(gl.TEXTURE0+unit);
    gl.bindTexture(gl.TEXTURE_2D,input?.texture || null);
  }
  try{
    const vao=own(gl.createVertexArray(),gl.deleteVertexArray);
    gl.bindVertexArray(vao);
    const triangle=own(gl.createBuffer(),gl.deleteBuffer);
    gl.bindBuffer(gl.ARRAY_BUFFER,triangle);
    gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,3,-1,-1,3]),gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0,2,gl.FLOAT,false,0,0);
    const scene=target(width,true),simple=program(fast);
    const base=resources.length;
    let charge,blur,signal,screen,history,next,temp,near,far,lines,advanced=false;
    try{
      charge=program(phosphor,["residual"]);blur=program(diffusion,["axis"]);
      signal=program(horizontal);screen=program(display,["wide"]);
      history=target();next=target();temp=target();near=target();far=target();
      lines=target(width*4);
      advanced=true;
    }catch(error){
      // Retain the single-pass path if the advanced targets fail.
      destroy(base);
      console.warn("Using lightweight CRT filter",error);
    }

    let scale=0,grille=0,valid=false;
    const quality=crtQuality();
    function pass(shader,input,output){
      gl.bindFramebuffer(gl.FRAMEBUFFER,output?output.frame:null);
      gl.viewport(0,0,output?output.w:gl.drawingBufferWidth,output?height:gl.drawingBufferHeight);
      gl.useProgram(shader.id);
      if(shader.scale)gl.uniform1f(shader.scale,scale);
      if(shader.grille)gl.uniform1f(shader.grille,grille);
      bind(0,input);
    }
    function draw(){gl.drawArrays(gl.TRIANGLES,0,3);}
    function scatter(input,output,radius){
      pass(blur,input,temp);gl.uniform2f(blur.axis,radius/width,0);draw();
      pass(blur,temp,output);gl.uniform2f(blur.axis,0,radius/height);draw();
    }
    function render(runtime,ms,mobile,sony){
      const size=gl.drawingBufferWidth/width;
      if(size!==scale || grille!==Number(sony) || ms<=0 || ms>100)valid=false;
      scale=size;grille=Number(sony);
      const tier=advanced?quality(scale,mobile,ms):0;
      gl.bindFramebuffer(gl.FRAMEBUFFER,scene.frame);
      runtime._web_render(1);
      gl.bindVertexArray(vao);
      if(tier===0){
        valid=false;
        pass(simple,scene,null);draw();
      }else{
        pass(charge,scene,next);
        bind(1,history);
        // Time constants are estimates in milliseconds. A stale frame must
        // never bleed through a game change, resize or return from suspension.
        const dt=valid?ms:1000;
        gl.uniform3f(charge.residual,Math.exp(-dt/3.1),Math.exp(-dt/3.6),Math.exp(-dt/2.5));
        draw();
        const swap=history;history=next;next=swap;valid=true;
        scatter(history,near,0.70);
        if(tier===2)scatter(near,far,2.35);
        pass(signal,history,lines);draw();
        pass(screen,lines,null);
        bind(1,near);bind(2,tier===2?far:near);
        gl.uniform1f(screen.wide,tier===2?0.012:0);
        draw();
        bind(2,null);bind(1,null);
      }
      bind(0,null);gl.bindVertexArray(null);
      return tier;
    }
    return {render,destroy,width,reset(){valid=false;}};
  }catch(error){
    destroy();throw error;
  }finally{
    gl.bindVertexArray(null);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.bindRenderbuffer(gl.RENDERBUFFER,null);
    gl.bindTexture(gl.TEXTURE_2D,null);gl.bindBuffer(gl.ARRAY_BUFFER,null);gl.useProgram(null);
  }
}
