"""Check an SSMS validation run with desktop Python and Pillow."""

import argparse
from pathlib import Path
from statistics import mean

from PIL import Image, ImageChops, ImageStat


def check(folder: Path) -> None:
    images = {}
    for number in range(1, 20):
        paths = list(folder.glob(f"{number:02d}_*.png"))
        if len(paths) != 1:
            raise ValueError(f"Expected one PNG for shot {number}, found {len(paths)}")
        with Image.open(paths[0]) as image:
            if image.size != (1280, 720) or image.format != "PNG":
                raise ValueError(f"Unexpected format or size for {paths[0]}")
            images[number] = image.convert("RGB")

    def difference(a, b):
        delta = ImageChops.difference(images[a], images[b])
        score = mean(ImageStat.Stat(delta).mean)
        print(f"{a:02d} vs {b:02d} mean absolute difference = {score:.3f} / 255")
        return score

    # Permit minor variation between frames from the renderer and temporal history.
    for a, b in [(1, 10), (2, 9), (12, 17), (2, 18)]:
        if difference(a, b) > 1.0:
            raise ValueError(f"Unexpected change between shots {a} and {b}")
    for a, b in [(1, 2), (2, 3), (3, 8), (5, 7), (14, 15)]:
        if difference(a, b) < 0.01:
            raise ValueError(f"Expected different results for shots {a} and {b}")
    if mean(ImageStat.Stat(images[14]).mean) < 128 or mean(ImageStat.Stat(images[15]).mean) > 2:
        raise ValueError("Expected a bright texture ramp and black empty curve")
    ortho = ImageStat.Stat(images[19])
    if max(ortho.stddev) > 1 or not 100 < mean(ortho.mean) < 210:
        raise ValueError("Expected a uniform, partially fogged orthographic wall")
    print("All 19 images passed the SSMS smoke checks.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Output folder printed by -SSMSValidate")
    check(parser.parse_args().folder)
