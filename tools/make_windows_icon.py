from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets" / "app-icon-source.png"
PNG_OUTPUT = ROOT / "assets" / "app-icon.png"
ICO_OUTPUT = ROOT / "assets" / "app.ico"

CANVAS_SIZE = 1024
PADDING = 56
ICON_SIZES = [(16, 16), (24, 24), (32, 32), (48, 48),
              (64, 64), (128, 128), (256, 256)]


def main() -> None:
    source = Image.open(SOURCE).convert("RGBA")
    alpha_box = source.getchannel("A").getbbox()
    if alpha_box is None:
        raise RuntimeError("图标源文件不包含可见内容。")

    subject = source.crop(alpha_box)
    available = CANVAS_SIZE - PADDING * 2
    subject.thumbnail((available, available), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (CANVAS_SIZE, CANVAS_SIZE), (0, 0, 0, 0))
    position = ((CANVAS_SIZE - subject.width) // 2,
                (CANVAS_SIZE - subject.height) // 2)
    canvas.alpha_composite(subject, position)
    canvas.save(PNG_OUTPUT, "PNG", optimize=True)
    canvas.save(ICO_OUTPUT, "ICO", sizes=ICON_SIZES)

    print(f"Wrote {PNG_OUTPUT}")
    print(f"Wrote {ICO_OUTPUT} with sizes: {ICON_SIZES}")


if __name__ == "__main__":
    main()
