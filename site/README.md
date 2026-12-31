# The website

One page that explains the app, lets people try it, and hands them the right download. It is written in Blood with [Blood Web](https://github.com/anomalyco/blood-web): the HTML is made when the site is built, and the parts people click run as WebAssembly. The 3D character is JavaScript, drawn with three.js.

```shell
npm ci
scripts/build.sh     # writes dist/
npm run serve        # http://127.0.0.1:4173
```

It needs Blood 0.0.27, Clang with `wasm-ld` (`clang` and `lld`), and Node 22.19 or newer.

| Folder    | What it holds                                                                                                  |
| --------- | -------------------------------------------------------------------------------------------------------------- |
| `parts/`  | What people click, and the facts on the page: languages, downloads, the assistant at work, the app's six rooms |
| `page/`   | The page around them, its styles, and the program that writes `dist/`                                          |
| `wasm/`   | Starts the parts in the browser                                                                                |
| `scene/`  | The character. It reads the page and reacts; it never decides what the page says                               |
| `public/` | Files copied as they are                                                                                       |

## Before you finish

```shell
blood check && blood lint && blood test
npm run lint
scripts/build.sh && npm test -- --trace off
```

## Putting it online

Every change to `main` that passes its checks goes to Cloudflare, where serving files is free. `cloudflare.config.ts` has the settings. The repo needs two Actions secrets:

- `CLOUDFLARE_API_TOKEN`: a token made from Cloudflare's "Edit Cloudflare Workers" template.
- `CLOUDFLARE_ACCOUNT_ID`: the account it goes to.

Without them the site is built and tested, but not put online.

## Things to know

- `parts/config.blood` holds the app's name, where the project is, and `RELEASED`. Set `RELEASED` to `true` after the first release: until then the download buttons lead to the project, because the files don't exist.
- Set `ORIGIN` there to the site's address once it has one. Shared links get their picture and address from it.
- The language list is a copy of the app's. A test fails when they differ.
- Browsers without 3D, and computers without a graphics card, get a drawn character and never download the scene. Add `#3d` to the address to see the real one there.
- Everything clickable shows the hand, and nothing a click opens just appears. `prefers-reduced-motion` turns movement down.
- Open the page with `#frames` to stop the clock and move it with `run(milliseconds)`. The tests do.

What the page includes from others is listed in [public/licenses.txt](public/licenses.txt).
