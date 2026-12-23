/* Renders the still pictures of the bust from site/bust.bin (after bust.py).
   Needs Playwright with Chromium. Usage: node site/src/render.cjs */
const { chromium } = require('playwright');
const fs = require('fs'), path = require('path');
const ROOT = path.resolve(__dirname, '../..');
const PICTURES = [
  ['app/img/bust.webp',1000,1000,{view:-32,tilt:14,zoom:.54,y:0,dens:21,x:.04}],
  ['site/img/turn.webp',800,800,{view:-180,tilt:34,yaw:-32,zoom:.58,y:-.02}],
  ['site/img/click.webp',800,800,{view:-180,tilt:17,roll:-22,x:-.2,zoom:.57,y:-.05}],
  ['site/img/back.webp',800,800,{view:-180,tilt:17,roll:22,x:.2,zoom:.57,y:-.05}], ['site/img/device.webp',1600,1000,{view:-28,tilt:30,y:1.05,x:0,zoom:1.05,dens:19}],
];
(async () => {
  const browser = await chromium.launch(), page = await browser.newPage();
  await page.route('http://bust.local/**', route => {
    const name = new URL(route.request().url()).pathname.slice(1);
    return name ? route.fulfill({ body: fs.readFileSync(path.join(ROOT, 'site', name)) }) : route.fulfill({ contentType: 'text/html', body: '<body>' });
  });
  await page.goto('http://bust.local/');
  await page.addScriptTag({ content: fs.readFileSync(path.join(ROOT, 'site/bust.js'), 'utf8') });
  for (const [file, w, h, pose] of PICTURES) {
    const data = await page.evaluate(async ([w, h, pose]) => {
      const c = document.createElement('canvas');
      c.style.cssText = `width:${w}px;height:${h}px`;
      document.body.append(c);
      (await Bust(c, '/bust.bin', { keep: 1, dpr: 1 })).draw(pose);
      const url = c.toDataURL('image/webp', .86);
      c.remove();
      return url;
    }, [w, h, pose]);
    fs.writeFileSync(path.join(ROOT, file), Buffer.from(data.split(',')[1], 'base64'));
    console.log(file);
  }
  fs.copyFileSync(path.join(ROOT, 'app/img/bust.webp'), path.join(ROOT, 'site/img/still.webp'));
  await browser.close();
})();
