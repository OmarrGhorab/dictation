import * as THREE from 'three';
import { INK } from './motion.js';
import { vec3, world, canvasTexture } from './studio.js';
import { fillColor } from './body-state.js';
import { faceTexture } from './face.js';

export const bodyUniforms = {
  uCore: {
    value: vec3(),
  },
  uRad: {
    value: vec3(1, 1, 1),
  },
  uHalf: {
    value: vec3(1, 1, 1),
  },
  uP: {
    value: 3,
  },
  uJ: {
    value: vec3(),
  },
  uFace: {
    value: faceTexture,
  },
  uFill: {
    value: 0,
  },
  uFillA: {
    value: 0,
  },
  uFillC: {
    value: fillColor,
  },
  uT: {
    value: 0,
  },
};

const BODY_VERTEX = `uniform vec3 uCore,uRad,uHalf,uJ;uniform float uP;varying vec3 vO;vec3 sN;
vec3 shp(vec3 p){vec3 d=normalize(p),a=abs(d)+1e-5;float t=pow(pow(a.x,uP)+pow(a.y,uP)+pow(a.z,uP),-1./uP);vec3 s=a*t,g=sign(d);sN=normalize(g*pow(s,vec3(uP-1.))/uRad);vec3 q=g*(uCore+s*uRad);vO=q/uHalf;float y=vO.y;q.xz*=1.-uJ.z*y;sN.y+=uJ.z*.8*(1.-abs(sN.y));sN=normalize(sN);q.x+=uJ.x*(y+1.)*(y+1.)*.25;q.z+=uJ.y*(y+1.)*(y+1.)*.25;return q;}
void main() {`;

const patchMaterial = (m) => {
  m.onBeforeCompile = (s) => {
    Object.assign(s.uniforms, bodyUniforms);
    s.vertexShader = s.vertexShader
      .replace('void main() {', BODY_VERTEX)
      .replace('#include <beginnormal_vertex>', 'vec3 sQ=shp(position);vec3 objectNormal=sN;')
      .replace(
        '#include <begin_vertex>',
        m.isMeshPhysicalMaterial ? 'vec3 transformed=sQ;' : 'vec3 transformed=shp(position);',
      );
    if (m.isMeshPhysicalMaterial)
      s.fragmentShader = s.fragmentShader
        .replace(
          'void main() {',
          'uniform sampler2D uFace;uniform float uFill,uFillA,uT;uniform vec3 uFillC;varying vec3 vO;void main() {',
        )
        .replace(
          '#include <color_fragment>',
          `#include <color_fragment>
    float lv=uFill*2.3-1.15+(sin(vO.x*4.+uT*3.4)*.05+sin(vO.x*7.-uT*2.3)*.025)*(1.-abs(uFill*2.-1.)*.6);float inF=smoothstep(.02,-.02,vO.y-lv)*uFillA;diffuseColor.rgb=mix(diffuseColor.rgb,uFillC,inF);float foam=smoothstep(.07,.0,abs(vO.y-lv+.02))*uFillA;
    vec4 fT=texture2D(uFace,vO.xy*.5+.5);float fM=fT.a*step(0.,vO.z);diffuseColor.rgb=mix(diffuseColor.rgb,vec3(0.),fM);`,
        )
        .replace(
          '#include <emissivemap_fragment>',
          '#include <emissivemap_fragment>\ntotalEmissiveRadiance+=fT.rgb*fM*1.12+uFillC*foam*.9+uFillC*inF*.12;',
        );
  };
  return m;
};

export const bodyMaterial = patchMaterial(
  new THREE.MeshPhysicalMaterial({
    color: INK,
    roughness: 0.3,
    clearcoat: 1,
    clearcoatRoughness: 0.09,
    ior: 1.5,
  }),
);

const bodyGeometry = new THREE.BoxGeometry(2, 2, 2, 39, 39, 39);

export const bodyMesh = new THREE.Mesh(bodyGeometry, bodyMaterial);

bodyMesh.customDepthMaterial = patchMaterial(
  new THREE.MeshDepthMaterial({
    depthPacking: THREE.RGBADepthPacking,
  }),
);

bodyMesh.castShadow = bodyMesh.receiveShadow = true;

bodyMesh.frustumCulled = false;

world.add(bodyMesh);

const shadowTexture = canvasTexture(128, 128, (c, w) => {
  const g = c.createRadialGradient(64, 64, 4, 64, 64, 62);
  g.addColorStop(0, 'rgba(8,13,40,.75)');
  g.addColorStop(0.5, 'rgba(8,13,40,.28)');
  g.addColorStop(1, 'rgba(8,13,40,0)');
  c.fillStyle = g;
  c.fillRect(0, 0, w, w);
});

shadowTexture.redraw();

export const contactShadow = new THREE.Mesh(
  new THREE.PlaneGeometry(1, 1),
  new THREE.MeshBasicMaterial({
    map: shadowTexture,
    transparent: true,
    depthWrite: false,
    toneMapped: false,
  }),
);

contactShadow.rotation.x = -Math.PI / 2;

world.add(contactShadow);

/* two gloves that act */
