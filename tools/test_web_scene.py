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


def main():
    """Lance les deux recettes dans des contextes de navigation isolés.
    @param none Aucun paramètre.
    @return Aucun (void).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_directory", type=Path)
    parser.add_argument("--channel", default="chrome", help="Canal Chromium installé.")
    args = parser.parse_args()
    handler = partial(SimpleHTTPRequestHandler, directory=args.build_directory)
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as playwright:
        thread = Thread(target=server.serve_forever)
        thread.start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/scene_probe.html"
            browser = playwright.chromium.launch(channel=args.channel, args=["--enable-unsafe-swiftshader"])
            print(f"Chromium {browser.version}")
            verify(browser, url, touch=False)
            verify(browser, url, touch=True)
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    main()
