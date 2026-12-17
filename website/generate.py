"""Build the localized static site using Python 3.10+."""
from html import escape, unescape
from pathlib import Path
import json
import zipfile

ROOT = Path(__file__).resolve().parent
DEST = ROOT / 'dist'
ARCHIVE = ROOT.parent / 'build' / 'ost2pst-site.zip'
REPO = 'https://github.com/Hyper-Beast/OST2PST'
HOST = 'https://ost2pst.kirin.work'
PRO = 'https://mailarchivepro.kirin.work'
STORE = 'https://apps.microsoft.com/detail/9PK80SGX7K82?cid=ost2pst_website'
PRO_STORE = 'https://apps.microsoft.com/detail/9nf5ljnfhjbg?cid=ost2pst_website'
VERSION = '1.2.6.0'
ZIP = f'{REPO}/releases/download/v{VERSION}/OST2PST-Windows-x64-v{VERSION}.zip'
EXTERNAL = 'target="_blank" rel="noopener noreferrer"'
routes = {'home': '', 'how': 'how-to-convert', 'without': 'without-outlook',
          'cli': 'command-line', 'faq': 'faq', 'privacy': 'privacy'}
strings = {p.stem: json.loads(p.read_text(encoding='utf8')) for p in sorted((ROOT / 'locales').glob('*.json'))}
assert len(strings) == 10 and all(t.keys() == strings['en-US'].keys() for t in strings.values())

icons = {
    'right': 'M9 5l7 7-7 7', 'left': 'M15 5l-7 7 7 7',
    'down': 'M6 9l6 6 6-6', 'arrow': 'M5 12h14m-6-6 6 6-6 6',
    'external': 'M6 18 18 6M7 6h11v11', 'close': 'M6 6l12 12M6 18 18 6',
    'menu': 'M3 7h18M3 17h18', 'globe': 'M2 12h20M12 2a10 10 0 1 0 .01 0M12 2a4.5 10 0 1 0 .01 0',
    'shield': 'M12 2 3.5 5.5V11Q4 18 12 22Q20 18 20.5 11V5.5ZM8.5 12l2.5 2.5 5-5',
    'swap': 'M3 7h17l-4-4m5 14H4l4 4', 'search': 'M10.5 3a7.5 7.5 0 1 0 .01 0M16 16l5 5',
    'mail': 'M4 4h16q2 0 2 2v12q0 2-2 2H4q-2 0-2-2V6q0-2 2-2ZM2 6l10 7L22 6',
    'file': 'M5 2h9l5 5v15H5ZM14 2v6h5M9 12h6M9 16h5',
    'export': 'M12 3v12m-5-5 5 5 5-5M4 15v5h16v-5',
    'gallery': 'M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2ZM3 17l5-5 4 4 3-3 6 6M15.5 7a1.5 1.5 0 1 0 .01 0',
    'expand': 'M3 9V3h6m6 0h6v6m0 6v6h-6m-6 0H3v-6',
    'windows': 'M2 2h9v9H2zM13 2h9v9h-9zM2 13h9v9H2zM13 13h9v9h-9z',
}


def icon(key):
    return f'<svg aria-hidden="true" viewBox="0 0 24 24" class="i-{key}"><path d="{icons[key]}"/></svg>'


def url(lang, page='home'):
    prefix = '' if lang == 'en-US' else lang.lower() + '/'
    return '/' + prefix + (routes[page] + '/' if routes[page] else '')


def render(lang, page):
    raw = strings[lang]
    t = {k: escape(v) for k, v in raw.items()}
    sep = '' if lang.startswith(('zh-', 'ja-')) else ' '
    home = url(lang)
    path = url(lang, page)
    localized = {l: url(l, page) for l in strings}
    alternate = ''.join(f'<link rel="alternate" hreflang="{l}" href="{HOST}{u}">\n'
                        for l, u in {**localized, 'x-default': localized['en-US']}.items())
    languages = ''.join(f'<a lang="{l}" hreflang="{l}" href="{u}"'
                        + (' aria-current="page"' if l == lang else '') + f'>{escape(strings[l]["name"])}</a>'
                        for l, u in localized.items())
    brand = f'<a class="brand" href="{home}"><img src="/assets/icon.png" width="38" height="38" alt="">OST2PST</a>'
    store_link = f'href="{STORE}" {EXTERNAL}'
    cta = f'<a class="btn primary" {store_link}>{icon("windows")}{t["get"]}</a>'
    github_icon = '<svg aria-hidden="true" class="github" viewBox="0 0 24 24"><path d="M12 .5a12 12 0 0 0-3.79 23.39c.6.11.82-.26.82-.58v-2.24c-3.34.73-4.04-1.42-4.04-1.42-.55-1.39-1.34-1.76-1.34-1.76-1.09-.75.08-.73.08-.73 1.21.09 1.84 1.24 1.84 1.24 1.07 1.84 2.81 1.31 3.5 1 .11-.78.42-1.31.76-1.61-2.67-.3-5.47-1.34-5.47-5.94 0-1.31.47-2.38 1.24-3.22-.12-.3-.54-1.52.12-3.18 0 0 1.01-.32 3.3 1.23a11.5 11.5 0 0 1 6 0c2.29-1.55 3.3-1.23 3.3-1.23.66 1.66.24 2.88.12 3.18.77.84 1.24 1.91 1.24 3.22 0 4.61-2.81 5.63-5.49 5.93.43.37.82 1.11.82 2.24v3.3c0 .32.22.7.83.58A12 12 0 0 0 12 .5Z"/></svg>'
    downloads = f'''<div class="buttons">{cta}
      <a class="btn secondary" href="{ZIP}" {EXTERNAL}>{icon("export")}{t["portable"]} <small>v{VERSION}</small></a></div>'''
    nav = f'''<a href="{url(lang,'how')}">{t["guide"]}</a>
      <a href="{url(lang,'cli')}">{t["cli"]}</a>
      <a href="{url(lang,'faq')}">{t["faq"]}</a>
      <a href="{home}#mailarchive-pro">MailArchive Pro</a>
      <a class="repo" href="{REPO}" {EXTERNAL}>{github_icon}GitHub</a>'''
    header = f'''<header><div class="wrap bar">{brand}
      <nav id="nav">{nav}</nav>
      <div class="actions"><details class="languages"><summary aria-label="{t["name"]}">{icon("globe")}<span>{t["name"]}</span>{icon("down")}</summary>
      <div>{languages}</div></details>
      <a class="btn small" {store_link}>{t["download"]}{icon("external")}</a>
      <button class="hamburger" aria-label="{t["guide"]} / {t["cli"]} / {t["faq"]} / GitHub" aria-controls="nav" aria-expanded="false">{icon("menu")}</button></div>
      </div></header>'''
    footer_links = ''.join(f'<a href="{url(lang,k)}">{t[label]}</a>' for k, label in
                           [('home','home'), ('how','guide'), ('faq','faq'), ('privacy','privacy')])
    footer = f'''<footer><div class="wrap">
      <div class="identity">{brand}<small>© 2026 Kirin Huang</small></div>
      <div class="footer-links">{footer_links}</div>
      <details class="support"><summary>{github_icon}GitHub {icon("down")}</summary>
      <div class="support-panel"><div class="compact-links">{footer_links}</div>
      <a href="{REPO}" {EXTERNAL}>GitHub {icon("external")}</a>
      <a href="{REPO}/issues" {EXTERNAL}>{t["bug"]}</a>
      <a href="{REPO}/releases/latest" {EXTERNAL}>{t["changes"]}</a>
      <a href="{REPO}/blob/main/LICENSE" {EXTERNAL}>MIT</a>
      <p>{t["warning"]}</p></div></details></div></footer>'''
    first = 2 if page == 'how' else 1
    order = [first, 3-first]
    captions = [t['source'], t['result']]
    size = 'width="1784" height="1061"' if lang == 'pt-BR' else 'width="1774" height="1009"'
    image = f'/assets/{lang}-{first}.webp'
    dots = ''.join(f'<button data-image="/assets/{lang}-{n}.webp" aria-label="{captions[n-1]}" aria-pressed="{str(n == first).lower()}"></button>' for n in order)
    arrows = ''.join(f'<button class="round {k}" aria-label="{t[k]}">{icon(direction)}</button>'
                     for k, direction in [('previous', 'left'), ('next', 'right')])
    gallery = f'''<figure id="screenshots" aria-label="{t["shots"]}">
       <div class="stage">{arrows}<button class="frame" aria-label="{t["zoom"]}">
       <img class="shot" src="{image}" {size} fetchpriority="high" alt="{captions[first-1]}"><span>{icon('expand')}</span></button></div>
       <div class="dots">{dots}</div><figcaption aria-live="polite">{captions[first-1]}</figcaption>
       <dialog aria-label="{t["shots"]}"><button class="round close" aria-label="{t["close"]}">{icon("close")}</button>
       <div class="viewport"><img alt=""></div>{arrows}<span class="counter"></span></dialog></figure>'''

    def pro_link(key, slug):
        return f'<a href="{PRO}{home}{slug}/" {EXTERNAL}>{t[key]} {icon("external")}</a>'

    pro_tools = ''.join(pro_link(k, slug) for k, slug in [
        ('ost', 'ost-viewer'), ('pst', 'pst-viewer'), ('repair', 'free-pst-repair'),
        ('fileReading', 'msg-eml-viewer'), ('exporting', 'email-export')])
    free = sep.join(t[k] for k in ('freeTools', 'freeFiles', 'freeExport'))
    reader = sep.join(t[k] for k in ('readerLimit', 'purchase'))
    promo = f'''<section class="wrap" id="mailarchive-pro"><div class="promo">
      <div class="pitch"><a class="brand" href="{PRO}{home}" {EXTERNAL}>
      <img src="/assets/pro.png" width="36" height="36" alt="">MailArchive Pro {icon('external')}</a>
      <h2>{t['proTitle']}</h2><p>{t['proIntro']}</p>
      <div class="features">{pro_tools}</div></div>
      <a class="preview" href="{PRO}{home}" {EXTERNAL}><img loading="lazy" width="1600" height="900"
       src="/assets/{lang}-pro.webp" alt="MailArchive Pro · {t['shots']}"></a>
      <div class="terms"><p>{free}</p><p>{reader}</p>
      <div><a href="{PRO}{home}pricing/" {EXTERNAL}>{t["pricing"]} · US$9.99 {icon('external')}</a> {t["note"]}</div></div>
      <a class="btn primary" href="{PRO_STORE}" {EXTERNAL}>{icon('windows')}MailArchive Pro · Microsoft Store {icon('external')}</a></div></section>'''

    steps = ''.join(f'<li><h3>{t[k]}</h3><p>{t[k+"Text"]}</p></li>' for k in ('source','dest','result'))
    instructions = f'<ol class="steps">{steps}</ol>'
    def related(key):
        return f'<a href="{url(lang,key)}">{t[key]} {icon("arrow")}</a>'

    guides = '<div class="related">' + ''.join(related(k) for k in ('how','without','cli') if page != k) + '</div>'
    system = f'Windows 11 x64 · Windows 10 x64 (Microsoft Store 1809+, {t["portable"]} 1607+)'
    formats = f'Unicode OST (4 KiB) → Unicode PST. {t["scope"]}'
    answers = {'costQ': t['cost'], 'systemQ': system, 'without': t['offline'], 'format': formats,
               'spaceQ': t['space'], 'resume': t['resumeText'],
               'compare': t['proIntro'] + '\n\nMailArchive Pro · ' + free + sep + reader}
    faq = ''.join(f'<details><summary>{t[q]}{icon("down")}</summary><p>{a}</p></details>' for q,a in answers.items())
    tag = 'h1' if page == 'faq' else 'h2'
    questions = f'<section class="narrow faq"><{tag}>{t["questions"]}</{tag}>{faq}</section>'
    title = f'{t[page]} | OST2PST'
    desc = t['lead']
    if page == 'home':
        title = f'OST2PST – {t["convertTitle"]} | Windows'
        body = f'''<div class="hero wrap">
          <h1>{t["title"]}<em>{t["accent"]}</em></h1><p>{desc}</p>{downloads}
          {gallery}</div><section class="wrap tools"><h2>{t["how"]}</h2>
          {instructions}{guides}</section>{promo}{questions}'''
    elif page in ('how', 'without'):
        desc = t['intro'] if page == 'how' else t['offline']
        sections = [('spaceQ', t['space']), ('resume', t['resumeText'])] if page == 'how' else [
            ('format', formats), ('systemQ', system)]
        extra = ''.join(f'<h2>{t[q]}</h2><p>{answer}</p>' for q, answer in sections)
        body = f'''<article class="wrap"><h1>{t[page]}</h1><p>{desc}</p>{downloads}
          <p class="install">{t['install']}</p>
          {instructions}{gallery}<div class="narrow">{extra}</div>{guides}</article>{promo}'''
    elif page == 'cli':
        title = f'{t["cli"]} · {t["convertTitle"]} | OST2PST'
        desc = t['cliLead']
        source = r'"C:\Mail\source.ost"'
        dest = r'"C:\Export\mailbox.pst"'
        commands = [('dry', f'--dry-run {source}'), ('how', f'{source} {dest}'),
                    ('resume', f'--resume {source} {dest}'), ('verify', f'--verify {dest}')]
        blocks = ''.join(f'''<h2>{t[k]}</h2><div class="command"><code>OST2PST.exe {args}</code>
          <button hidden data-done="{t["copied"]}">{t["copy"]}</button></div>''' for k,args in commands)
        body = f'''<article class="wrap"><h1>OST2PST · {t["cli"]}</h1><p>{desc}</p>
          <div class="narrow">{blocks}<p>{t["resumeText"]}</p><p>{t["resultText"]}</p>
          <a href="{REPO}#cli-usage" {EXTERNAL}>GitHub · CLI →</a></div>{downloads}{guides}</article>'''
    elif page == 'faq':
        desc = t['questions'] + ' · ' + t['cost']
        body = questions + guides + promo
    else:
        desc = t['privacyText']
        body = f'''<section class="narrow policy"><h1>{t["privacy"]}</h1>
          <p>{desc}</p><p>{t["referral"]}</p><a href="{REPO}/blob/main/PRIVACY.md" {EXTERNAL}>OST2PST · {t["privacy"]} ↗</a>
          <p><a href="https://privacy.microsoft.com/privacystatement" {EXTERNAL}>Microsoft · {t["privacy"]} ↗</a></p></section>'''
    schema = {'@context': 'https://schema.org', '@type': 'WebPage', 'url': HOST + path,
              'inLanguage': lang, 'name': unescape(title), 'description': unescape(desc)}
    if page == 'home':
        schema.update({'@type': 'SoftwareApplication', 'name': 'OST2PST', 'operatingSystem': unescape(system),
                       'applicationCategory': 'UtilitiesApplication', 'downloadUrl': STORE, 'screenshot': HOST + image,
                       'license': 'https://opensource.org/license/mit/', 'isAccessibleForFree': True, 'sameAs': REPO,
                       'author': {'@type': 'Person', 'name': 'Kirin Huang'},
                       'offers': {'@type': 'Offer', 'price': '0', 'priceCurrency': 'USD', 'url': STORE}})
    elif page == 'faq':
        schema.update({'@type': 'FAQPage', 'mainEntity': [
            {'@type': 'Question', 'name': raw[q], 'acceptedAnswer': {'@type': 'Answer', 'text': unescape(a)}}
            for q,a in answers.items()]})
    if len(desc) > 190:
        desc = desc[:185].rsplit(' ', 1)[0] + '…'
    return f'''<!doctype html>
<html lang="{lang}"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title><meta name="description" content="{desc}">
<link rel="canonical" href="{HOST}{path}">
{alternate}<meta property="og:title" content="{title}"><meta property="og:description" content="{desc}">
<meta property="og:image" content="{HOST}{image}"><meta property="og:url" content="{HOST}{path}">
<meta name="theme-color" content="#060913"><link rel="icon" href="/assets/icon.png">
<link rel="preload" href="/assets/inter.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="/assets/site.css"><script defer src="/assets/site.js"></script>
<script type="application/ld+json">{json.dumps(schema, ensure_ascii=False)}</script>
</head><body class="{'home' if page == 'home' else 'guide' if page in ('how', 'without') else 'info'}"><div class="sky" aria-hidden="true"><canvas></canvas></div>
{header}<main>{body}</main>{footer}</body></html>'''


def build():
    files = {}
    links = []
    for lang in strings:
        for page in routes:
            path = url(lang, page)
            files[path[1:] + 'index.html'] = render(lang, page)
            links.append(f'<url><loc>{HOST}{path}</loc></url>')
        for n in (1, 2, 'pro'):
            key = f'assets/{lang}-{n}.webp'
            files[key] = (ROOT / key).read_bytes()
    for name in ('site.css', 'site.js', 'icon.png', 'pro.png', 'inter.woff2', 'Inter-LICENSE.txt'):
        files['assets/' + name] = (ROOT / 'assets' / name).read_bytes()
    files['robots.txt'] = f'User-agent: *\nAllow: /\nSitemap: {HOST}/sitemap.xml\n'
    files['sitemap.xml'] = '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' + '\n'.join(links) + '\n</urlset>'
    files['404.html'] = '<!doctype html><html lang="en"><meta charset="utf-8"><title>404 | OST2PST</title><link rel="stylesheet" href="/assets/site.css"><main class="narrow"><h1>404</h1><a href="/">OST2PST →</a></main></html>'
    DEST.mkdir(exist_ok=True, parents=True)
    ARCHIVE.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(ARCHIVE, 'w', zipfile.ZIP_DEFLATED) as archive:
        for key, content in files.items():
            dest = DEST / key
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.write_bytes(content.encode() if isinstance(content, str) else content)
            archive.write(dest, key)
    print(len(links), 'pages:', ARCHIVE)


if __name__ == '__main__':
    build()
