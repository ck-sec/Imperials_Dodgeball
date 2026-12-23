// Draws the artwork the renderer places in the hall: the lockup on the floor, the lettering on the end wall
// and the print on the balls. Each picture is stored as raw RGBA with an 8 byte header (width, height).
// Needs Playwright with Chromium.  Usage: node art.js <output folder>
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');
const sharp = require('sharp');

const root = path.resolve(__dirname, '../..');
const out = path.resolve(process.argv[2] || '.');
const font = fs.readFileSync(path.join(root, 'fonts/JTUSjIg69CK48gW7PXoo9Wlhyw.woff2')).toString('base64');
const crestFile = path.join(root, 'cropped-Vienna-Imperials-03-1.png');
const crest = fs.readFileSync(crestFile).toString('base64');
const style = `<style>
  @font-face { font-family: Bebas; src: url(data:font/woff2;base64,${font}) }
  * { margin: 0; box-sizing: border-box }
  body { background: transparent; font-family: Bebas; overflow: hidden; line-height: 1; white-space: nowrap }
</style>`;

async function draw(browser, name, width, height, html) {
  const page = await browser.newPage({ viewport: { width, height } });
  await page.setContent(style + html);
  await page.evaluate(() => document.fonts.ready);
  const png = await page.screenshot({ omitBackground: true });
  const { data, info } = await sharp(png).ensureAlpha().raw().toBuffer({ resolveWithObject: true });
  const header = Buffer.alloc(8);
  header.writeUInt32LE(info.width, 0);
  header.writeUInt32LE(info.height, 4);
  fs.writeFileSync(path.join(out, name + '.rgba'), Buffer.concat([header, data]));
  await page.close();
}

// The balls carry a one-colour print: keep only the dark outline of the crest.
async function crestOutline() {
  const { data, info } = await sharp(crestFile).resize(860).ensureAlpha().raw().toBuffer({ resolveWithObject: true });
  for (let i = 0; i < data.length; i += 4) {
    const light = (0.2126 * data[i] + 0.7152 * data[i + 1] + 0.0722 * data[i + 2]) / 255;
    data[i + 3] = Math.round(data[i + 3] * Math.min(1, Math.max(0, (0.4 - light) / 0.12)));
    data[i] = data[i + 1] = data[i + 2] = 0;
  }
  return (await sharp(data, { raw: info }).png().toBuffer()).toString('base64');
}

(async () => {
  const browser = await chromium.launch();
  // floor: 6.4 m x 3.6 m at 480 px/m
  await draw(browser, 'floor', 3072, 1728, `
    <img src="data:image/png;base64,${crest}" style="position:absolute;left:1024px;top:92px;height:640px">
    <div style="position:absolute;inset:985px 0 auto;text-align:center;color:#fff;font-size:436px;letter-spacing:.012em">VIENNA IMPERIALS</div>`);
  // end wall: 13 m x 3.4 m at 200 px/m
  await draw(browser, 'wall', 2600, 680, `
    <div style="position:relative;top:42px;text-align:center;color:#F3F5FA;font-size:800px;line-height:680px;letter-spacing:.01em">IMPERIALS</div>`);
  // ball print, projected flat onto one side of the ball
  await draw(browser, 'print', 1024, 1024, `
    <div style="position:absolute;inset:0;display:grid;place-content:center;justify-items:center;color:#000">
      <img src="data:image/png;base64,${await crestOutline()}" style="width:500px">
      <div style="font-size:118px;letter-spacing:.06em;margin-top:22px">IMPERIALS</div>
    </div>`);
  await browser.close();
})();
