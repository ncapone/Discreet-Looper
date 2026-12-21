import asyncio, sys, hashlib
from playwright.async_api import async_playwright
PAGE = 'file:///home/claude/page/index.html'
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--no-sandbox'])
        pg = await b.new_page(viewport={'width': 1200, 'height': 900}, accept_downloads=True)
        errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
        await pg.goto(PAGE); await pg.wait_for_timeout(500)
        await pg.screenshot(path='/home/claude/page/shot_idle.png')
        await pg.set_input_files('#file', '/home/claude/syx/f.syx'); await pg.wait_for_timeout(300)
        print('after load:', await pg.text_content('#st1'), '|', await pg.text_content('#msg'))
        for name, s, r in (('both', True, True), ('spring', True, False), ('revox', False, True)):
            await pg.set_checked('#optS', s); await pg.set_checked('#optR', r)
            await pg.click('#go'); await pg.wait_for_selector('#links a', timeout=5000)
            async with pg.expect_download() as d:
                await pg.click('#links a')
            dl = await d.value; path = await dl.path()
            got = open(path, 'rb').read(); want = open(f'/home/claude/page/out_{name}.syx', 'rb').read()
            print(name, dl.suggested_filename, 'identical to verified build:', got == want)
            if name == 'both': await pg.screenshot(path='/home/claude/page/shot_built.png', full_page=False)
        await pg.set_checked('#optS', False); await pg.set_checked('#optR', False)
        print('none selected -> button disabled:', await pg.is_disabled('#go'), '|', await pg.text_content('#msg'))
        await pg.set_input_files('#file', '/home/claude/page/out_both.syx'); await pg.wait_for_timeout(300)
        print('patched file:', await pg.text_content('#msg'))
        open('/tmp/x.syx', 'wb').write(open('/home/claude/syx/f.syx', 'rb').read()[:9000])
        await pg.set_input_files('#file', '/tmp/x.syx'); await pg.wait_for_timeout(300)
        print('truncated file:', await pg.text_content('#msg'))
        m = await b.new_page(viewport={'width': 400, 'height': 860}); await m.goto(PAGE); await m.wait_for_timeout(400)
        sw = await m.evaluate('document.documentElement.scrollWidth'); print('mobile scrollWidth', sw)
        await m.screenshot(path='/home/claude/page/shot_mobile.png')
        print('page errors:', errs)
        await b.close()
asyncio.run(main())
