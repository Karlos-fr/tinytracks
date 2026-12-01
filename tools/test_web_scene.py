#!/usr/bin/env python3
"""@file test_web_scene.py
@brief Vérifie la scène WebGL2, les pressions et le signal audio dans Chromium.
"""

import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
from threading import Thread
from time import monotonic

from PIL import Image
from playwright.sync_api import sync_playwright


# L'instrumentation relève les échantillons réellement fournis au graphe audio.
# Elle ne modifie ni les données audio ni la politique d'activation du navigateur.
MONITOR = """
window.tinytracksProbe = { webgl2: false, peak: 0 };
const getContext = HTMLCanvasElement.prototype.getContext;
HTMLCanvasElement.prototype.getContext = function(type, ...rest) {
    const context = getContext.call(this, type, ...rest);
    if (this.id === "canvas" && type === "webgl2" && context) {
        window.tinytracksProbe.webgl2 = true;
    }
    return context;
};
const descriptor = Object.getOwnPropertyDescriptor(
    ScriptProcessorNode.prototype, "onaudioprocess");
Object.defineProperty(ScriptProcessorNode.prototype, "onaudioprocess", {
    ...descriptor,
    set(callback) {
        descriptor.set.call(this, typeof callback !== "function" ? callback : function(event) {
            callback.call(this, event);
            for (const sample of event.outputBuffer.getChannelData(0)) {
                window.tinytracksProbe.peak = Math.max(window.tinytracksProbe.peak, Math.abs(sample));
            }
        });
    }
});
"""


def pixel(canvas):
    """Relit le pixel central de la scène composée par le navigateur.
    @param canvas Localisateur du canevas de la scène.
    @return Triplet rouge, vert, bleu.
    """
    with Image.open(BytesIO(canvas.screenshot())) as image:
        return image.convert("RGB").getpixel((image.width // 2, image.height // 2))


def wait_for_pixel(canvas, matches):
    """Attend l'affichage effectif d'une nouvelle image.
    @param canvas Localisateur du canevas.
    @param matches Prédicat de reconnaissance du pixel attendu.
    @return Dernière couleur correspondante. Lève RuntimeError après trois secondes.
    """
    deadline = monotonic() + 3
    while True:
        color = pixel(canvas)
        if matches(color):
            return color
        if monotonic() >= deadline:
            raise RuntimeError(f"Couleur inattendue au centre du canevas : {color}.")


def verify(browser, url, touch):
    """Vérifie une première interaction avec la politique audio par défaut.
    @param browser Navigateur Chromium démarré par Playwright.
    @param url Adresse HTTP locale de la scène compilée.
    @param touch Active l'émulation tactile au lieu de la souris.
    @return Aucun (void). Lève RuntimeError en cas de non-conformité.
    """
    with browser.new_context(has_touch=touch, viewport={"width": 800, "height": 600}) as context:
        page = context.new_page()
        messages = []
        errors = []
        page.on("console", lambda entry: messages.append(entry.text))
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.add_init_script(MONITOR)
        page.goto(url)
        page.wait_for_function("window.tinytracksProbe.webgl2")
        canvas = page.locator("#canvas")
        try:
            before = wait_for_pixel(canvas, lambda rgb: rgb[2] > 220 and 100 < rgb[1] < 145 and rgb[0] < 20)
        except RuntimeError as error:
            raise RuntimeError(f"{error} Journal : {messages}. Erreurs JavaScript : {errors}.") from error
        if page.evaluate("window.tinytracksProbe.peak") != 0:
            raise RuntimeError("Un signal audio a été émis avant la première pression.")

        with page.expect_console_message(
            predicate=lambda entry: f"{'contact tactile' if touch else 'clic souris'}, cube orange" in entry.text,
            timeout=10000,
        ):
            if touch:
                canvas.tap()
            else:
                canvas.click()

        page.wait_for_function("window.tinytracksProbe.peak > 0.05", timeout=10000)
        after = wait_for_pixel(canvas, lambda rgb: rgb[0] > 220 and 125 < rgb[1] < 190 and rgb[2] < 25)
        if errors:
            raise RuntimeError(f"Erreurs JavaScript : {errors}.")
        peak = page.evaluate("window.tinytracksProbe.peak")
        print(f"{'Tactile' if touch else 'Souris'} : WebGL2, {before} puis {after}, crête audio {peak:.3f}.")


def verify_graphics(browser, url):
    """Provoque une perte WebGL puis vérifie la reconstruction dans la même page.
    @param browser Navigateur Chromium démarré par Playwright.
    @param url Adresse HTTP locale de la sonde graphique.
    @return Aucun (void). Lève RuntimeError en cas de non-conformité.
    """
    with browser.new_context() as context:
        page = context.new_page()
        errors = []
        messages = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.on("console", lambda entry: messages.append(entry.text))
        canvas = page.locator("#canvas")
        try:
            with page.expect_console_message(
                predicate=lambda entry: "P0.07 WEB cycle=1 succes=1" in entry.text,
                timeout=10000,
            ):
                page.goto(url)
            green = lambda rgb: rgb[0] < 10 and 120 <= rgb[1] <= 136 and rgb[2] < 10
            before = wait_for_pixel(canvas, green)
            lost = canvas.evaluate("""async canvas => {
                const gl = canvas.getContext("webgl2");
                const extension = gl.getExtension("WEBGL_lose_context");
                const event = new Promise(resolve =>
                    canvas.addEventListener("webglcontextlost", resolve, {once: true}));
                window.tinytracksRestore = () => extension.restoreContext();
                extension.loseContext();
                await event;
                return gl.isContextLost();
            }""")
            if not lost:
                raise RuntimeError("Le navigateur n'a pas perdu son contexte WebGL.")
            with page.expect_console_message(
                predicate=lambda entry: "P0.07 WEB cycle=2 succes=1" in entry.text,
                timeout=10000,
            ):
                page.evaluate("window.tinytracksRestore()")
            after = wait_for_pixel(canvas, green)
            if errors:
                raise RuntimeError(f"Erreurs JavaScript : {errors}.")
            print(f"WebGL2 : contexte perdu puis restauré dans la même page. RGB {before} puis {after}.")
        except Exception as error:
            raise RuntimeError(f"Recette graphique : {messages}. Erreurs JavaScript : {errors}.") from error


def main():
    """Lance les deux recettes dans des contextes de navigation isolés.
    @param none Aucun paramètre.
    @return Aucun (void).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_directory", type=Path)
    parser.add_argument("--channel", default="chrome", help="Canal Chromium installé.")
    parser.add_argument("--graphics", action="store_true", help="Vérifie la perte de contexte WebGL.")
    args = parser.parse_args()
    handler = partial(SimpleHTTPRequestHandler, directory=args.build_directory)
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as playwright:
        thread = Thread(target=server.serve_forever)
        thread.start()
        try:
            root = f"http://127.0.0.1:{server.server_port}"
            browser = playwright.chromium.launch(channel=args.channel, args=["--enable-unsafe-swiftshader"])
            print(f"Chromium {browser.version}")
            if args.graphics:
                verify_graphics(browser, f"{root}/graphics_probe.html")
            else:
                verify(browser, f"{root}/scene_probe.html", touch=False)
                verify(browser, f"{root}/scene_probe.html", touch=True)
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    main()
