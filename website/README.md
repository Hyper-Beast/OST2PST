# OST2PST website

The static site targets [ost2pst.kirin.work](https://ost2pst.kirin.work/). It has ten languages, with English at the root. HTML, metadata, the sitemap and the upload ZIP are generated using only the Python 3.10+ standard library.

## Local preview

Run these commands from this directory.

```sh
python generate.py
python -m http.server 8795 --bind 127.0.0.1 --directory dist
```

Open [the local preview](http://127.0.0.1:8795/). For optional browser tests in another terminal, install Playwright with `npm install --no-save --package-lock=false playwright`, run `npx playwright install chromium` and then `node test.cjs`. You can also select an installed Edge browser by setting the environment variable `BROWSER_CHANNEL` to `msedge`.

## Cloudflare Workers Builds

Connect this repository to a dedicated Worker and select the following settings.

| Setting | Value |
| --- | --- |
| Production branch | `main` |
| Root directory | `website` |
| Build command | `python generate.py` |
| Deploy command | `npx wrangler deploy --assets ./dist` |
| Custom domain | `ost2pst.kirin.work` |

The connected Worker supplies the name. Set the build watch path to `website/**` to skip unrelated changes. For a manual upload use `../build/ost2pst-site.zip`. The ZIP contains static files only.

## Updating content

- Update `VERSION` in `generate.py` after the matching Windows x64 ZIP is available on GitHub Releases. Verify the download before publishing.
- Edit translations in `locales/`. Each page uses the matching localized MailArchive Pro pages. Both Microsoft Store product links use the fixed campaign ID `ost2pst_website` and include no user identifiers.
- The screenshots are from public product listings and use sample mail. Keep real mailbox data out of this directory.
- Inter is distributed under the [SIL Open Font License](assets/Inter-LICENSE.txt).
