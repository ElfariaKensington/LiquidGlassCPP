// Render each background once per size. The resulting RGBA pixels go into
// LiquidGlassCPP's backdrop layer, so every control samples the same artwork.
function createWallpaperRenderer() {
    const canvas = document.createElement("canvas");
    const gl = canvas.getContext("webgl2", {alpha: false, depth: false, antialias: false});
    if (!gl) throw Error("WebGL 2 is required.");
    const program = gl.createProgram();
    const compile = (stage, source) => {
        const shader = gl.createShader(stage);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(program, shader);
        gl.deleteShader(shader);
    };
    compile(gl.VERTEX_SHADER, `#version 300 es
    void main() {
        vec2 p = vec2(gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.);
        gl_Position = vec4(p, 0., 1.);
    }`);
    compile(gl.FRAGMENT_SHADER, `#version 300 es
    precision highp float;
    uniform vec2 resolution;
    uniform int scene;
    uniform bool portraitLayout;
    out vec4 pixel;

    float hash(vec2 p) {
        vec3 p3 = fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
        p3 += dot(p3, p3.yzx + 33.33);
        return fract((p3.x + p3.y) * p3.z);
    }
    float noise(vec2 p) {
        vec2 f = fract(p);
        vec2 i = floor(p);
        f = f*f*(3.-2.*f);
        return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),
                   mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
    }
    float bell(float x, float width) { x /= width; return exp(-x*x); }

    // A satin fold with a sharp lit lip and a wide, softly reflected underside.
    vec3 fold(vec3 base, float depth, float x, vec3 shade, vec3 sheen, float grain) {
        float w = max(.0005, fwidth(depth));
        float v = max(0., depth);
        vec3 col = mix(sheen,shade, smoothstep(.0,1.,sqrt(v)));
        col = mix(col, vec3(1.,.97,1.), .74*bell(v,.016) + .23*bell(v,.16));
        col += .13*bell(v-.084, .048)*vec3(.72,1.,1.);
        col += .14*bell(v-.41, .19)*vec3(.08,.36,.95);
        float fiber = (v + sin(v*2.+x*3.)*.038)*355.;
        float thin = pow(.5+.5*cos(fiber), 6.);
        col += grain*(thin-.17)*bell(v-.22,.32)*(1.-smoothstep(.6,2.,fwidth(fiber)));
        col += .23*vec3(.55,.72,1.)*bell(v-.91,.32);
        return mix(base, col, smoothstep(-w, w, depth));
    }

    vec3 silk(vec2 uv, bool dark) {
        float x = uv.x, y = uv.y;
        vec3 sky = mix(vec3(.86,.91,1.),vec3(1.,.89,.94),smoothstep(.1,.8,x));
        sky = mix(sky,vec3(.75,.70,1.),smoothstep(0.,.5,y));
        sky += .12*bell(x-.41,.33)*bell(y-.08,.18);
        float a = .39 - .23*sin(4.35*x-1.92) - .22*x;
        float b = .54 - .31*sin(4.21*x-1.64) - .17*x;
        float c = .70 - .37*sin(4.96*x-1.53) - .05*x;
        float d = .92 - .26*sin(5.15*x-1.54) + .055*x;
        float e = .84 + .23*sin(4.9*x-1.24) + .015*x;
        float curl = .092*sin(x*8.+1.)+.088*cos(3.5*x+.4);
        vec3 rose = vec3(1.,.47,.66), coral = vec3(1.,.71,.59);
        vec3 azure = vec3(.05,.25,1.), deep = vec3(.105,.055,.57);
        vec3 iris = vec3(.47,.17,.98), lilac = vec3(.67,.61,1.);
        vec3 ice = vec3(.31,.91,1.);
        if (dark) {
            sky = mix(vec3(.025,.032,.09),vec3(.14,.12,.32),y);
            iris = vec3(.18,.08,.48); rose = vec3(.92,.19,.37); coral = vec3(.98,.21,.13);
            ice = vec3(.85,.47,.95); lilac = vec3(.34,.19,.74);
            azure = vec3(.08,.12,.34); deep = vec3(.019,.009,.07);
        }
        vec3 col = mix(sky, lilac, .45*bell(y-a,.115));
        col = fold(col, (y-a)*3.1, x, mix(iris,rose,smoothstep(.26,.88,x)),
                   mix(ice,coral,smoothstep(.03,.66,x)), .11);
        col = fold(col, (y-b)*2.9, x, mix(azure,deep,smoothstep(.12,.55,x)),
                   mix(ice,lilac,smoothstep(.18,.5,x)), .32);
        col = fold(col, (y-c)*(2.5+curl), x, mix(iris,deep,smoothstep(.02,.58,x)),
                   mix(azure,rose,smoothstep(.12,.85,x)), .17);
        col = fold(col, (y-d)*3.5, x, mix(deep,iris,x),
                   mix(ice,lilac,smoothstep(.16,.79,x)), .24);
        col = fold(col, (y-e)*2.25, x, mix(azure,lilac,smoothstep(.0,.36,x)), ice, .05);
        if (dark) col *= .71 + .17*sin(uv.y*10.+uv.x*5.);
        else col = mix(col,vec3(.96,.88,1.),.52*smoothstep(.7,1.,x));
        return col;
    }
    vec3 dusk(vec2 uv) {
        float x = uv.x, y = uv.y;
        vec3 sky = mix(vec3(.99,.84,.84), vec3(1.,.48,.34), smoothstep(.04,.63,y));
        float sun = length((uv-vec2(.27,.33))*vec2(portraitLayout ? 1.15 : resolution.x/resolution.y,1.));
        sky = mix(sky, vec3(1.,.93,.69), .7*bell(sun,.32));
        sky = mix(sky,vec3(1.,1.,.88),1.-smoothstep(.107,.11,sun));
        for (int i=0; i<8; ++i) {
            float f = float(i);
            float h = .32 + f*.074 + .058*sin(7.*x+f*1.68) + .027*cos(10.*x-f*.67);
            for (int j=0;j<7;j++) {
                float p = exp2(float(j));
                h += (noise(vec2(8.*p*x, f*7.+p))-.5)*.083/p;
            }
            vec3 ink = mix(vec3(.97,.38,.29),vec3(.113,.067,.20),f/7.);
            ink += .18*vec3(.98,.49,.47)*smoothstep(.0,.094,y-h);
            sky = mix(sky,ink,smoothstep(h-.002,h+.002,y));
        }
        return sky;
    }
    vec3 lagoon(vec2 uv) {
        vec2 p = (uv-vec2(.47,.57))*vec2(1.36,.91);
        float r = length(p), a = atan(p.y,p.x);
        float u = r + .036*sin(4.*a + 9.*r) + .022*sin(3.*a-3.*r);
        vec3 sea = mix(vec3(.055,.28,.37),vec3(.17,.79,.66),smoothstep(0.,.55,u));
        float light = sin(2.8*uv.y+1.3);
        for (int i=1; i<8; ++i) {
            float f = float(i);
            float v = u*10. - f + .13*cos(f+a);
            vec3 hue = mix(vec3(.045,.49,.54),vec3(.79,1.,.86),.5+.5*cos(f*.6+a));
            sea = fold(sea,v,uv.x, sea*.72,hue,.14);
        }
        return mix(sea,vec3(.87,1.,.98),.69*light*light*smoothstep(.21,.7,r));
    }
    void main() {
        vec2 uv = gl_FragCoord.xy/resolution;
        if (portraitLayout) {
            uv.x = uv.x*.64 + .018;
            uv.y = mix(uv.y*1.78, .82 + uv.y*.28, smoothstep(.5,.88,uv.y));
        }
        vec3 col = scene == 1 ? dusk(uv) : scene == 2 ? lagoon(uv) : silk(uv,scene==3);
        float grain = hash(gl_FragCoord.xy)-.5;
        pixel = vec4(col + grain*.021,1.);
    }`);
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    const uniform = name => gl.getUniformLocation(program, name);
    return (scene, width, height, portraitLayout = false) => {
        canvas.width = width;
        canvas.height = height;
        gl.useProgram(program);
        gl.viewport(0, 0, width, height);
        gl.uniform2f(uniform("resolution"), width, height);
        gl.uniform1i(uniform("scene"), scene);
        gl.uniform1i(uniform("portraitLayout"), portraitLayout);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        const image = new ImageData(width, height);
        gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(image.data.buffer));
        return image;
    };
}
