#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install Chengyu's light and dark Freedesktop icon themes from the vector source."""

import argparse
from collections import defaultdict
from dataclasses import dataclass
import math
from os.path import relpath
from pathlib import Path


def stroke(data, width=5):
    return f'<path d="{data}" fill="none" stroke="currentColor" stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round"/>'


def ink(data):
    return f'<path d="{data}" fill="currentColor" fill-rule="evenodd"/>'


def dot(x, y, radius=3):
    return f'<circle cx="{x}" cy="{y}" r="{radius}" fill="currentColor"/>'


def block(x, y, width, height, radius=2):
    return f'<rect x="{x}" y="{y}" width="{width}" height="{height}" rx="{radius}" fill="currentColor"/>'


def ring(x, y, size, thickness):
    # GTK's symbolic recolorer ignores strokes. A closed stroke is painted
    # as a solid blob, so the outline has to be a filled even-odd frame.
    inner = size - 2 * thickness
    return ink(
        f"M{x:g} {y:g}H{x + size:g}V{y + size:g}H{x:g}Z"
        f"M{x + thickness:g} {y + thickness:g}H{x + thickness + inner:g}"
        f"V{y + thickness + inner:g}H{x + thickness:g}Z"
    )


def slab(x, y, width, height):
    return ink(f"M{x:g} {y:g}H{x + width:g}V{y + height:g}H{x:g}Z")


def bar(x1, y1, x2, y2, width):
    dx, dy = x2 - x1, y2 - y1
    length = math.hypot(dx, dy)
    px, py = -dy / length * width / 2, dx / length * width / 2
    return (
        ink(
            f"M{x1 + px:.2f} {y1 + py:.2f}L{x2 + px:.2f} {y2 + py:.2f}"
            f"L{x2 - px:.2f} {y2 - py:.2f}L{x1 - px:.2f} {y1 - py:.2f}Z"
        )
        + dot(x1, y1, width / 2)
        + dot(x2, y2, width / 2)
    )


@dataclass(frozen=True)
class Icon:
    context: str
    names: tuple[str, ...]
    shape: str
    large: str = ""


def app(names, shape, large=""):
    return Icon("Applications", tuple(names.split()), shape, large)


def action(names, shape):
    return Icon("Actions", tuple(names.split()), shape)


def place(names, shape, large=""):
    return Icon("Places", tuple(names.split()), shape, large)


def status(names, shape):
    return Icon("Status", tuple(names.split()), shape)


def device(names, shape):
    return Icon("Devices", tuple(names.split()), shape)


def mime(names, shape):
    return Icon("MimeTypes", tuple(names.split()), shape)


def category(names, shape):
    return Icon("Categories", tuple(names.split()), shape)


# All geometry shares the same 64-unit em square. The larger icons use a
# fuller, irregular brush contour with clouds drawn into the silhouette.
FOLDER = stroke("M8 27V17Q8 13 13 13H25L32 20H50Q57 20 57 27V49Q57 54 51 54H13Q8 54 8 48V29Z")
FOLDER_BRUSH = ink("M5 19C5 12 9 8 16 8H28C33 8 35 11 37 14C38 16 40 16 45 16C48 15 50 15 53 16L48 21C40 22 34 22 32 18C30 14 29 14 25 14H16C12 14 11 16 11 19V26C16 22 23 23 31 23C40 23 44 19 49 18C57 15 62 20 62 26C62 33 57 36 52 35C48 34 46 31 47 28C48 25 51 24 53 26C49 26 51 31 54 30C58 29 57 24 54 23C48 21 42 29 33 30H18C13 30 11 33 11 37V48C11 52 13 54 18 54H49C54 54 56 51 56 47V38L62 35V48C62 56 57 60 50 60H17C9 60 5 56 5 48Z")
OPEN_FOLDER = stroke("M9 45V16H25L32 22H52V28M8 49L15 29H59L51 51H9Z")
DOWN = stroke("M32 26V44M24 36L32 44L40 36", 4.5)
UP = stroke("M32 44V25M24 33L32 25L40 33", 4.5)
FOLDER_MARK = stroke("M8 26V16Q8 13 12 13H25L31 19H51Q56 19 56 24V49Q56 53 51 53H12Q8 53 8 49Z", 4.5)

TERMINAL = stroke("M13 19L27 32L13 46M33 47H52", 7)
TERMINAL_BRUSH = '<g transform="translate(0 -4)">' + ink("M19 11C14 9 8 13 7 19C6 24 9 28 13 32L23 41L10 53C6 57 11 62 15 58L31 44C34 42 34 39 31 37L17 25C12 21 12 17 16 16C19 15 21 17 20 19C20 20 18 20 17 19C17 23 23 24 25 20C27 15 23 11 19 11Z") + stroke("M36 55H55", 6.8) + '</g>'
CAPTURE = stroke("M11 23V16Q11 11 16 11H23M41 11H48Q53 11 53 16V23M53 41V48Q53 53 48 53H41M23 53H16Q11 53 11 48V41", 6) + dot(32, 32, 5)
CAPTURE_BRUSH = ink("M7 23V16Q7 8 15 8H22Q26 8 26 11Q26 14 22 14H16Q13 14 13 17V23Q13 27 10 27Q7 27 7 23ZM39 8H48Q57 8 57 17V23Q57 27 54 27Q51 27 51 23V17Q51 14 48 14H39Q35 14 35 11Q35 8 39 8ZM57 41V48Q57 56 49 56H41Q37 56 37 53Q37 50 41 50H48Q51 50 51 47V41Q51 37 54 37Q57 37 57 41ZM25 56H16Q7 56 7 48V41Q7 37 10 37Q13 37 13 41V48Q13 50 16 50H25Q29 50 29 53Q29 56 25 56Z") + dot(32, 32, 5.7)
MONITOR = block(9, 36, 11, 16) + block(26, 25, 11, 27) + block(43, 13, 11, 39)
MONITOR_BRUSH = "".join(
    f'<g transform="translate({x} {58 - height})">' +
    ink(f"M0 12C0 9 3 8 5 8C9 8 11 5 9 3C8 1 5 2 5 4C6 5 8 5 8 4C10 9 3 10 2 5C0 0 7 -4 11 -1C14 1 15 4 15 8V{height - 2}Q15 {height} 12 {height}H3Q0 {height} 0 {height - 3}Z") + '</g>'
    for x, height in ((7, 23), (25, 34), (43, 47))
)
BACKUP_FRAME = stroke("M13 24V48Q13 54 19 54H45Q51 54 51 48V24M10 18H54", 5.5)
BACKUP_ARROW = stroke("M22 37A11 11 0 1 1 28 47M22 29V37H29", 4.3)
BACKUP = BACKUP_FRAME + BACKUP_ARROW
BACKUP_BRUSH = ink("M7 17C9 14 10 13 16 13C25 13 27 13 33 7C38 2 45 4 46 8C49 14 43 17 39 14C37 13 37 11 39 10C38 14 44 13 43 9C42 6 36 8 34 13C32 18 40 21 46 17C52 13 55 14 58 18L60 21C62 24 60 26 57 26H8C4 26 3 24 5 21Z") + stroke("M10 32V50Q10 57 17 57H47Q54 57 54 50V32", 5) + stroke("M24 41A9 9 0 1 1 29 49M24 34V41H30", 4.2)
SETTINGS = stroke("M8 22H17M27 22H55M8 43H37M47 43H55", 5.7) + stroke("M27 22A5 5 0 1 0 17 22A5 5 0 1 0 27 22ZM47 43A5 5 0 1 0 37 43A5 5 0 1 0 47 43Z", 4.5)
SLIDER_CURL = ink("M48 19C53 19 56 18 56 15.5C56 13.7 54 13 52.8 14.1C51.8 15.2 52.5 16.4 54 16.4C52 18.3 49.3 16.4 49.9 13.8C50.6 10.4 54.8 9.5 57.3 11.3C60.4 13.4 60.9 17 59.2 20.3C57.5 23.6 54.8 24.6 49 24.6H47V19Z")
SETTINGS_BRUSH = stroke("M7 22H17M30 22H50M7 44H33M46 44H50", 5.4) + SLIDER_CURL + '<g transform="translate(0 22)">' + SLIDER_CURL + '</g>' + stroke("M30 22A6.5 6.5 0 1 0 17 22A6.5 6.5 0 1 0 30 22ZM46 44A6.5 6.5 0 1 0 33 44A6.5 6.5 0 1 0 46 44Z", 4.8)

# The existing Chengyu cloud-island mark, drawn independently of its raster
# texture. Its compact silhouette preserves the three facing cloud curls.
SEAL = stroke("M49 18C45 11 39 21 33 19C28 17 23 22 19 18C14 13 21 10 26 10C29 10 31 5 36 7C41 9 39 15 35 15C32 15 32 12 34 12", 4.4) + stroke("M16 21C13 25 22 22 22 27C22 32 11 34 12 42M23 23C32 24 31 33 22 37C11 42 13 51 28 54", 3.7) + stroke("M25 48C22 37 35 36 36 31C37 24 43 24 45 33C46 35 51 36 51 42C52 47 46 44 43 45C37 49 33 44 29 45M43 44C45 38 35 36 36 41M24 46C19 55 38 47 45 51C51 55 39 61 32 58C28 56 31 53 33 55", 3.7)
SEAL_BRUSH = ink("M18 15C19 11 23 9.5 27 9.5C30 9.5 31 6 34 5.3C39 4 43 6.5 43 10.5C43 15 38.5 17.5 35.5 16.5C32 15.4 32.5 12.9 34.6 11.9C35.8 11.3 37 11.6 37.4 12.5C35.3 12.3 35.6 14.8 37.7 14C39.5 13.4 40.6 10.2 38 9.3C34.4 8.2 31.8 11.5 28.2 11.8C23.2 12.3 21.5 14.2 22.4 17C23.3 19.7 26.2 16.9 29.7 17.7C33.2 18.5 36.1 20.2 40.5 17.6C45.8 14.3 50.1 12.7 52.4 17.4C53 18.6 53.3 20 52.4 20.5C52.9 17.2 49.2 15.1 45.2 18.1C39.5 22.4 34.8 22.4 30.4 20C27.1 18.1 25 20.5 21.9 20.4C18.4 20.2 17 17.8 18 15Z") + ink("M17.8 19.4C14.4 23 17.2 23 20 23C24.4 23.2 25.5 26.6 23.2 29.6C21 32.6 15.4 33 12.8 36.8C11.5 38.5 11.2 40.1 11.2 41.5C9.4 36.4 13.7 33 17.8 30.1C20.3 28.3 21.6 26.3 19.9 25.1C18.5 24 15.8 25.4 14.3 23.7C12.9 21.8 14.6 19.7 17.8 19.4ZM24.8 20.9C34.6 22.2 33.2 32.8 25.6 35.7C19 38.2 16.6 41.7 17.8 46.6C19 51 23.6 53.3 30.6 53.3C22.6 54.4 15.8 52.5 13.8 47.2C11.5 41.3 16.4 36.1 22.6 34C27.2 32.4 30.8 29.4 28.8 24.5C28 22.6 26.6 21.6 24.8 20.9Z") + ink("M27 46.7C23.4 41 25.2 35.5 31.7 33.6C34.5 32.7 35.2 30.1 36.5 27.4C38.5 22.6 43.7 22.5 46.2 25.8C48.6 29 47.4 31.5 50.2 33.1C54 35.3 54.5 38.4 53.9 41.8C53.2 46.1 50.8 43.9 47.7 43.9C44 43.9 42.8 46.9 39 46.4C35.3 45.9 32.2 43.5 28.5 44.9C31.2 41.9 35 43.7 38.7 43.8C41.4 43.8 42.8 40.2 40.5 39.7C39 39.3 38 40.8 39.4 41.9C35.7 43.1 34.5 39.6 37.1 37.5C39.6 35.3 44 36.3 44.3 39.3C44.4 41.8 46.3 42 49.1 41.7C51.6 41.4 50.7 37.7 48 35.9C43 33.9 45.2 30.2 42.6 28.6C39.3 26.9 37.2 30.4 36.5 33.5C35.4 37.5 32.6 36.6 29.5 39.2C27.3 41.1 26.1 44.1 27 46.7Z") + ink("M24.5 44C21.9 49 27.6 49.1 33.4 48.5C40.4 47.8 49 46.2 51 51.5C53.3 57.6 44.9 60.4 37.2 60.9C31.1 61.3 27.8 59.2 28.9 56.2C29.8 52.6 35.5 52.1 36.1 55.3C36.3 56.5 35.8 57.3 34.9 57.9C35 55.8 31.8 55.9 32.4 57.8C33.3 60.1 42.6 58.6 44.5 55.9C46.5 53 42.4 51.5 38 51C31.1 50.6 24 52.6 22.7 48.5C22.3 47.1 22.7 45.3 24.5 44Z")
IMAGE = stroke("M9 16H55V49H9ZM9 44L21 33L29 40L43 26L55 38", 5) + dot(22, 25, 3)
IMAGE_BRUSH = ink("M14 11C10 11 7 13 7 18V47C7 53 10 55 15 55H50C55 55 57 52 57 47V18C57 13 54 11 49 11ZM15 17H49Q51 17 51 19V43L43 34C41 32 39 32 37 34L29 43L23 38Q21 36 19 38L13 44V19Q13 17 15 17Z") + stroke("M33 28C37 24 42 26 45 24C48 21 45 17 42 20", 3.5) + dot(21, 26, 4)
BOOK = stroke("M32 20Q22 13 9 16V47Q22 44 32 52Q42 44 55 47V16Q42 13 32 20V51", 5)
BOOK_BRUSH = ink("M8 13C18 10 25 12 32 17C39 12 49 10 56 13C59 14 59 17 59 21V48C59 52 56 54 52 53C43 51 38 53 33 57Q32 58 31 57C25 53 20 51 12 53C8 54 5 52 5 48V18Q5 14 8 13ZM11 18V47C18 46 24 47 29 50V22C24 18 18 16 11 18ZM35 22V50C40 47 46 46 53 47V18C46 16 40 18 35 22Z") + stroke("M40 31C43 29 47 31 48 28C49 25 46 24 45 26M41 39L48 37", 3)
DISPLAY = stroke("M8 14H56V43H8ZM32 43V50M22 51H42", 5.4)
REMOTE = DISPLAY + stroke("M19 28H43M19 28L25 22M19 28L25 34M43 28L37 22M43 28L37 34", 3.5)
REMOTE_BRUSH = stroke("M8 18Q8 14 13 14H46C50 14 55 14 55 19V42Q55 46 51 46H13Q8 46 8 42ZM32 46V53M21 54H43", 5.5) + stroke("M18 29H42M18 29L24 23M18 29L24 35M42 29C46 29 48 25 46 23C45 21 42 22 43 24", 4.2)
DISK = stroke("M12 13H52L57 43V49H7V43Z M8 41H56", 4.8) + dot(47, 45, 2)
PARTITION = stroke("M10 12H54V51H10ZM36 12V51M36 32H54", 5)
PARTITION_BRUSH = ink("M10 12C10 9 12 8 16 8H48Q55 8 55 15V48Q55 55 49 55H15Q9 55 9 49ZM15 14V49H32V14ZM38 14V30H49V14ZM38 36V49H49V36Z") + stroke("M19 41C23 41 24 35 20 35", 3.2)
TRASH = stroke("M13 18H51M24 18V11H40V18M17 20L20 52H44L47 20M27 26V45M37 26V45", 4.8)
FULL_TRASH = TRASH + stroke("M17 15L23 9L31 15L36 8L46 16", 3)
SEARCH = stroke("M44 27A16 16 0 1 0 12 27A16 16 0 1 0 44 27ZM40 39L54 53", 5.5)
INFO = stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM32 29V43", 5.5) + dot(32, 21)
GLOBE = stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM11 32H53M32 11C18 24 18 40 32 53C46 40 46 24 32 11Z", 4.1)
LOCK = stroke("M14 29H50V53H14ZM22 29V22A10 10 0 1 1 42 22V29M32 37V45", 4.8)
KEY = stroke("M36 24A11 11 0 1 0 14 24A11 11 0 1 0 36 24ZM32 32L52 52M44 44L50 38M49 49L55 43", 4.5)
PERSON = stroke("M42 20A10 10 0 1 0 22 20A10 10 0 1 0 42 20ZM13 51C13 32 51 32 51 51Z", 4.8)
CLOCK = stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM32 19V33L41 39", 5)
CALENDAR = stroke("M11 15H53V52H11ZM11 26H53M22 10V20M42 10V20", 4.5) + dot(32, 39, 4)
LINK = stroke("M27 25L34 18C40 12 49 12 53 17C57 22 55 29 51 33L43 41M37 39L30 46C24 52 15 52 11 47C7 42 9 35 13 31L21 23M23 41L41 23", 5)
PROXY = stroke("M11 18H53M11 46H53M19 12L11 18L19 24M45 40L53 46L45 52M27 22Q35 27 29 37Q23 47 18 40", 4.5)
ROBOT = stroke("M13 22H51V48H13ZM32 12V22M9 29V41M55 29V41M22 40H42", 4.5) + dot(25, 31, 3) + dot(39, 31, 3)
BRIGHT = dot(32, 32, 10) + stroke("M32 8V15M32 49V56M8 32H15M49 32H56M15 15L20 20M44 44L49 49M49 15L44 20M20 44L15 49", 4.2)
MOON = ink("M48 40C32 43 21 27 28 12C15 15 9 26 10 36C11 49 22 56 34 54C42 53 47 47 48 40Z")
BATTERY_FRAME = stroke("M9 22H51V43H9ZM53 28H57V37H53", 4.7)
CHARGING_BATTERY = stroke("M9 13H51V51H9ZM53 25H57V39H53", 4.7) + ink("M33 17L24 29H31L29 37L41 25H34L37 17Z")
NETWORK = stroke("M8 25Q32 5 56 25M15 34Q32 20 49 34M23 42Q32 35 41 42", 4.7) + dot(32, 51, 3.5)
ETHERNET = stroke("M18 15H46V30L39 38H25L18 30ZM25 15V22M32 15V22M39 15V22M32 38V53M17 53H47", 4.7)
BLUETOOTH = stroke("M32 9V55L46 43L19 21M32 9L46 21L19 43", 5)
VOLUME = ink("M9 25H18L30 15V49L18 39H9Z")
VOLUME_WAVES = (stroke("M37 25Q45 32 37 39", 4.8), stroke("M44 18Q58 32 44 46", 4.8), stroke("M51 12Q68 32 51 52", 4.2))
MUTE = VOLUME + stroke("M38 25L52 39M52 25L38 39", 4.5)
BELL = stroke("M14 43L20 36L22 24Q23 16 32 16Q41 16 42 24L44 36L50 43ZM27 50Q32 56 37 50M32 11V15", 4.7)
MIC = stroke("M25 18A7 7 0 1 1 39 18V33A7 7 0 1 1 25 33ZM18 31V34A14 14 0 0 0 46 34V31M32 48V54M25 54H39", 4.7)
SLASH = stroke("M11 53L53 11", 4.5)
POWER = stroke("M32 9V30M20 15A21 21 0 1 0 44 15", 5.2)
HEADPHONES = stroke("M11 35V31A21 21 0 0 1 53 31V35M11 35H20V51H11ZM44 35H53V51H44Z", 4.7)
KEYBOARD = stroke("M7 18H57V46H7ZM15 27H19M24 27H28M34 27H38M44 27H49M17 36H24M29 36H45", 4.4)
MOUSE = stroke("M19 23A13 13 0 0 1 45 23V42A13 13 0 0 1 19 42ZM32 19V29", 4.9)
PRINTER = stroke("M16 12H48V24M16 44H8V25H56V44H48M16 36H48V53H16Z", 4.7) + dot(47, 30, 2)
CAMERA = stroke("M8 21H22L25 15H39L42 21H56V49H8ZM41 34A9 9 0 1 0 23 34A9 9 0 1 0 41 34Z", 4.7)
CHIP = stroke("M17 17H47V47H17ZM26 26H38V38H26ZM9 23H17M9 32H17M9 41H17M47 23H55M47 32H55M47 41H55M23 9V17M32 9V17M41 9V17M23 47V55M32 47V55M41 47V55", 3.8)
MEMORY = stroke("M9 18H55V43H9ZM17 43V50M26 43V50M38 43V50M47 43V50M17 26H24V35H17ZM28 26H35V35H28ZM39 26H46V35H39Z", 3.9)

PLUS = stroke("M32 14V50M14 32H50", 6)
MINUS = stroke("M14 32H50", 6)
CLOSE = stroke("M18 18L46 46M46 18L18 46", 6)
CHECK = stroke("M14 32L26 44L51 19", 6)
BACK = stroke("M47 32H16M16 32L30 18M16 32L30 46", 5.4)
FORWARD = stroke("M17 32H48M48 32L34 18M48 32L34 46", 5.4)
CHEVRON_LEFT = stroke("M38 17L23 32L38 47", 5.8)
CHEVRON_RIGHT = stroke("M26 17L41 32L26 47", 5.8)
CHEVRON_DOWN = stroke("M17 25L32 40L47 25", 5.8)
CHEVRON_UP = stroke("M17 39L32 24L47 39", 5.8)
COPY = stroke("M24 22H51V53H24ZM39 22V11H13V42H24", 4.8)
SAVE = stroke("M13 12H44L52 20V52H13ZM23 12V25H41V12M22 52V36H43V52", 4.8)
CUT = stroke("M13 44A6 6 0 1 0 25 44A6 6 0 1 0 13 44ZM39 44A6 6 0 1 0 51 44A6 6 0 1 0 39 44ZM23 39L45 13M41 39L19 13", 4.5)
PASTE = stroke("M20 17H12V53H52V17H44M21 13H43V23H21ZM21 33H43M21 43H43", 4.5)
REFRESH = stroke("M50 23A19 19 0 1 0 51 39M50 14V24H40", 5.2)
UNDO = stroke("M14 29H35Q50 29 50 44M14 29L26 18M14 29L26 40", 5.6)
REDO = stroke("M50 29H29Q14 29 14 44M50 29L38 18M50 29L38 40", 5.6)
ROTATE = stroke("M15 23A19 19 0 1 1 13 40M14 14V25H25", 5.2)
MORE = dot(15, 32, 4) + dot(32, 32, 4) + dot(49, 32, 4)
MENU = stroke("M13 19H51M13 32H51M13 45H51", 5)
GRID = block(10, 10, 18, 18) + block(36, 10, 18, 18) + block(10, 36, 18, 18) + block(36, 36, 18, 18)
LIST = stroke("M22 17H52M22 32H52M22 47H52", 5) + dot(12, 17) + dot(12, 32) + dot(12, 47)
PIN = stroke("M23 13H41M25 14V29L16 39H48L39 29V14M32 40V53", 4.9)
VISIBLE = stroke("M8 32Q32 4 56 32Q32 60 8 32Z", 4.7) + dot(32, 32, 7)
EDIT = stroke("M14 42L41 15L49 23L22 50L12 52ZM35 21L43 29", 4.7)
WARNING = stroke("M32 10L56 51H8ZM32 24V36", 4.7) + dot(32, 43, 2.4)
ERROR = stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM24 24L40 40M40 24L24 40", 4.7)
HELP = stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM24 25A8 8 0 1 1 37 31Q32 34 32 37", 4.5) + dot(32, 44, 2.5)
DOWNLOAD = stroke("M32 10V40M21 30L32 41L43 30M12 43V52H52V43", 5)
UPLOAD = stroke("M32 44V14M21 23L32 13L43 23M12 43V52H52V43", 5)
MOVE = stroke("M32 9V55M9 32H55M26 15L32 9L38 15M26 49L32 55L38 49M15 26L9 32L15 38M49 26L55 32L49 38", 4)
MAXIMIZE = stroke("M11 11H53V53H11Z", 5)
# view-restore stays the 850a6675 stroke. Only the window-* names go through
# gtk_icon_info_load_symbolic. Two full restore rings cross inside the front
# hole and leave a 2px gap at 16px, so the back frame is just the rim the
# front frame does not cover.
RESTORE = stroke("M13 22H42V51H13ZM23 22V13H51V41H42", 4.6)
WINDOW_MINIMIZE = block(14, 29, 36, 6, 3)
WINDOW_MAXIMIZE = ring(11, 11, 42, 5)
WINDOW_RESTORE = slab(16, 8, 40, 8) + slab(48, 8, 8, 40) + ring(8, 16, 40, 8)
WINDOW_CLOSE = bar(18, 18, 46, 46, 6) + bar(46, 18, 18, 46, 6)
MUSIC = stroke("M27 46V17L50 12V40M27 46C27 39 13 40 13 46C13 52 27 52 27 46ZM50 40C50 33 36 34 36 40C36 46 50 46 50 40Z", 4.8)
VIDEO = stroke("M9 16H55V48H9ZM14 16V48M50 16V48", 4.5) + ink("M27 23V41L42 32Z")
DOCUMENT = stroke("M15 9H37L50 22V55H15ZM37 9V23H50", 4.3)
TEXT = DOCUMENT + stroke("M23 30H42M23 38H42M23 46H36", 3.4)
PDF = DOCUMENT + stroke("M24 45Q37 39 37 28Q37 25 34 27Q27 36 41 45Q48 47 46 43Q43 38 24 45Z", 2.5)
ARCHIVE = DOCUMENT + stroke("M31 12V38ZM28 18H34M28 25H34M28 32H34M27 43H35V49H27Z", 3.5)
CODE = DOCUMENT + stroke("M25 32L20 37L25 42M39 32L44 37L39 42M35 29L29 45", 3)
TYPE = stroke("M12 51L28 13H35L52 51M18 38H46", 5)
BOOKMARK = stroke("M19 11H45V53L32 43L19 53Z", 4.8)
STAR = ink("M32 7L39 24L58 26L44 39L48 58L32 48L16 58L20 39L6 26L25 24Z")
SPEECH = stroke("M11 14H53V42H34L22 52V42H11ZM20 25H44M20 33H37", 4.5)
TOUCH = stroke("M9 32V12H55V32M20 52L13 42Q12 38 16 37L23 41V24Q23 20 27 20Q31 20 31 24V33H42Q48 33 48 39L45 52Z", 4.3)
WINDOW = stroke("M9 13H55V51H9ZM9 23H55", 4.7)
SHARE = stroke("M20 29L44 17M20 35L44 47M21 32A6 6 0 1 0 9 32A6 6 0 1 0 21 32ZM55 14A6 6 0 1 0 43 14A6 6 0 1 0 55 14ZM55 50A6 6 0 1 0 43 50A6 6 0 1 0 55 50Z", 4.2)


ICONS = [
    app("chengyu-launcher chengyu-launcher-symbolic chengyu-desktop org.chengyu.welcome chengyu-welcome start-here-chengyu", SEAL, SEAL_BRUSH),
    app("org.kde.dolphin dolphin system-file-manager", FOLDER, FOLDER_BRUSH),
    app("utilities-terminal utilities-terminal-symbolic org.kde.konsole konsole terminal system-run", TERMINAL, TERMINAL_BRUSH),
    app("spectacle org.kde.spectacle spectacle-symbolic", CAPTURE, CAPTURE_BRUSH),
    app("utilities-system-monitor org.kde.plasma-systemmonitor plasma-systemmonitor", MONITOR, MONITOR_BRUSH),
    app("kup kcm_kup org.kde.kup kup-daemon", BACKUP, BACKUP_BRUSH),
    app("preferences-system preferences-system-symbolic systemsettings org.kde.systemsettings", SETTINGS, SETTINGS_BRUSH),
    app("gwenview org.kde.gwenview org.kde.gwenview_importer", IMAGE, IMAGE_BRUSH),
    app("okular org.kde.okular", BOOK, BOOK_BRUSH),
    app("krfb krdp org.kde.krdpserver preferences-system-network-remote", REMOTE, REMOTE_BRUSH),
    app("partitionmanager org.kde.partitionmanager", PARTITION, PARTITION_BRUSH),
    app("hwinfo kinfocenter org.kde.kinfocenter computer-information ktip", INFO),
    app("internet-web-browser web-browser", GLOBE),
    app("system-search org.kde.milou krunner", SEARCH),
    category("preferences-system-network-proxy network-proxy chengyu-proxy", PROXY),
    category("chengyu-agent applications-ai preferences-system-agent", ROBOT),
    category("preferences-desktop-display preferences-desktop-display-randr preferences-desktop-resolution preferences-desktop-screen", DISPLAY),
    category("preferences-desktop-theme preferences-desktop-theme-global preferences-desktop-appearance preferences-desktop-color preferences-desktop-wallpaper preferences-desktop-plasma-theme preferences-desktop-plasma", BRIGHT),
    category("preferences-system-users system-users preferences-desktop-user", PERSON),
    category("preferences-desktop-user-password", KEY),
    category("preferences-system-network preferences-system-network-connection applications-internet", NETWORK),
    category("preferences-desktop-keyboard preferences-desktop-keyboard-shortcut preferences-desktop-keyboard-shortcuts preferences-desktop-input-method", KEYBOARD),
    category("preferences-desktop-mouse preferences-desktop-touchpad", MOUSE),
    category("preferences-system-time preferences-desktop-date-and-time", CLOCK),
    category("preferences-system-power-management preferences-system-energy", POWER),
    category("preferences-system-privacy preferences-system-security preferences-security", LOCK),
    category("preferences-system-bluetooth", BLUETOOTH),
    category("multimedia-volume-control preferences-desktop-sound applications-multimedia preferences-desktop-multimedia", VOLUME + "".join(VOLUME_WAVES[:2])),
    category("applications-all applications-all-symbolic applications-utilities applications-system", GRID),
    category("applications-graphics", IMAGE),
    category("applications-office", BOOK),
    category("applications-development", CODE),
    category("applications-accessories", EDIT),
    category("applications-education", BOOK),
    category("applications-games preferences-desktop-gaming", stroke("M20 24H44Q53 24 54 38L55 44Q55 50 48 46L40 40H24L16 46Q9 50 9 44L10 38Q11 24 20 24ZM17 32H27M22 27V37", 4) + dot(43, 31) + dot(48, 36, 2)),
    category("preferences-system-backup system-backup", BACKUP),
    category("preferences-desktop-accessibility", dot(32, 13, 4.5) + stroke("M13 23L32 26L51 23M32 26V39M32 39L21 54M32 39L43 54", 5)),
    category("preferences-desktop preferences-system-splash", DISPLAY),
    category("preferences-desktop-baloo preferences-desktop-search plasma-search", SEARCH),
    category("preferences-desktop-locale", GLOBE),
    category("preferences-system-session-services", LIST),
    category("preferences-system-login", PERSON),
    category("preferences-system-windows preferences-desktop-theme-applications", WINDOW),
    category("preferences-desktop-peripherals", CHIP),
    category("preferences-system-disks", DISK),
    category("preferences-desktop-default-applications", WINDOW + stroke("M20 36L28 43L44 30", 4.4)),
    category("preferences-desktop-cursors", ink("M15 8V51L26 39L34 56L42 52L34 35H50Z")),
    category("preferences-desktop-tablet", stroke("M9 13H53V22M53 41V51H9ZM23 40L27 28L48 7L56 15L35 36Z", 4.5)),
    category("preferences-desktop-touchscreen", TOUCH),
    category("preferences-desktop-animations", ink("M29 13V51L55 32Z") + stroke("M13 23H20M8 32H20M13 41H20", 4.7)),
    category("preferences-desktop-feedback", SPEECH),
    category("preferences-desktop-font kfontview", TYPE),
    category("preferences-desktop-font-installer", stroke("M9 49L21 16H27L39 49M14 37H34M48 15V31M40 23H56", 4.7)),
    category("preferences-desktop-icons", GRID),
    category("lighttable", IMAGE),
    category("preferences-desktop-notifications preferences-desktop-notification-bell", BELL),
    place("folder folder-symbolic inode-directory", FOLDER, FOLDER_BRUSH),
    place("folder-open folder-open-symbolic document-open-folder", OPEN_FOLDER),
    place("folder-download folder-downloads folder-download-symbolic org.chengyu.downloads", FOLDER_MARK + DOWN),
    place("folder-upload folder-upload-symbolic", FOLDER_MARK + UP),
    place("user-home go-home go-home-symbolic folder-home", stroke("M9 30L32 11L55 30M16 27V51H48V27M27 51V38H37V51", 4.8)),
    place("user-trash user-trash-symbolic trash-empty", TRASH),
    place("user-trash-full user-trash-full-symbolic trash-full", FULL_TRASH),
    place("folder-documents folder-documents-symbolic", FOLDER_MARK + stroke("M22 29H42M22 36H42M22 43H37", 3.2)),
    place("folder-pictures folder-images folder-pictures-symbolic", FOLDER_MARK + stroke("M17 43L26 34L32 39L41 31L47 39", 3.2) + dot(22, 30, 2.5)),
    place("folder-videos folder-videos-symbolic", FOLDER_MARK + ink("M27 29V44L42 37Z")),
    place("folder-music folder-music-symbolic", FOLDER_MARK + '<g transform="translate(13 16) scale(.63)">' + MUSIC + '</g>'),
    place("user-desktop folder-desktop user-desktop-symbolic", DISPLAY),
    place("folder-remote network-workgroup", FOLDER_MARK + stroke("M20 32H44M20 42H44M23 30L20 32L23 35M41 39L44 42L41 45", 3)),
    place("folder-publicshare", FOLDER_MARK + '<g transform="translate(15 16) scale(.55)">' + LINK + '</g>'),
    place("folder-favorites folder-bookmarks", FOLDER_MARK + ink("M32 25L35 33L44 34L37 39L39 47L32 42L25 47L27 39L20 34L29 33Z")),
    place("folder-new folder-new-symbolic", FOLDER_MARK + stroke("M32 27V45M23 36H41", 3.8)),
    device("computer computer-laptop video-display monitor", DISPLAY),
    device("drive-harddisk drive-harddisk-symbolic drive-harddisk-root", DISK),
    device("drive-removable-media drive-removable-media-usb media-removable", stroke("M21 22H43V51H21ZM24 12H40V22M29 16V20M35 16V20", 4.6)),
    device("media-optical drive-optical", stroke("M53 32A21 21 0 1 0 11 32A21 21 0 1 0 53 32ZM38 32A6 6 0 1 0 26 32A6 6 0 1 0 38 32Z", 4.7)),
    device("input-keyboard input-keyboard-symbolic", KEYBOARD),
    device("input-mouse input-touchpad input-mouse-symbolic", MOUSE),
    device("printer printer-symbolic", PRINTER),
    device("camera-photo camera-video camera-web", CAMERA),
    device("audio-headphones audio-headset", HEADPHONES),
    device("audio-input-microphone microphone", MIC),
    device("audio-speakers audio-card", VOLUME + VOLUME_WAVES[0]),
    device("cpu cpu-symbolic computer-processor", CHIP),
    device("memory memory-symbolic", MEMORY),
    status("network-wireless network-wireless-symbolic", NETWORK),
    status("network-wired network-wired-symbolic network-wired-activated", ETHERNET),
    status("network-wired-disconnected network-wired-disconnected-symbolic network-wired-unavailable", ETHERNET + SLASH),
    status("network-wireless-offline network-wireless-disconnected network-wireless-unavailable network-wireless-offline-symbolic network-wireless-disabled network-wireless-off", NETWORK + SLASH),
    status("network-wireless-available network-wireless-acquiring network-wireless-on network-wireless-hotspot", NETWORK),
    status("network-vpn network-vpn-symbolic", LOCK),
    status("network-flightmode network-flightmode-on airplane-mode-symbolic", ink("M29 8Q32 4 35 8V25L55 39V44L35 35V48L44 54V58L32 54L20 58V54L29 48V35L9 44V39L29 25Z")),
    status("bluetooth bluetooth-symbolic bluetooth-active bluetooth-connected", BLUETOOTH),
    status("bluetooth-disabled bluetooth-disabled-symbolic bluetooth-offline", BLUETOOTH + SLASH),
    status("notifications notification notifications-symbolic notification-symbolic notification-empty", BELL),
    status("notification-active notification-active-symbolic notification-new notifications-new notification-progress-active", BELL + dot(49, 15, 4)),
    status("notification-inactive notification-progress-inactive", BELL),
    status("notifications-disabled notifications-disabled-symbolic notification-disabled do-not-disturb", BELL + SLASH),
    status("audio-volume-muted audio-volume-muted-symbolic audio-volume-muted-rtl", MUTE),
    status("microphone-sensitivity-muted microphone-sensitivity-muted-symbolic audio-input-microphone-muted", MIC + SLASH),
    status("microphone-sensitivity-high microphone-sensitivity-medium microphone-sensitivity-low", MIC),
    status("screen-brightness screen-brightness-symbolic brightness-high brightness-low display-brightness display-brightness-symbolic", BRIGHT),
    status("redshift-status-off redshift-status-on night-light-symbolic preferences-system-nightlight", MOON),
    status("battery battery-symbolic", BATTERY_FRAME + block(13, 26, 33, 13)),
    status("battery-missing battery-missing-symbolic battery-absent", BATTERY_FRAME + SLASH),
    status("security-high object-locked object-locked-symbolic system-lock-screen system-lock-screen-symbolic", LOCK),
    status("object-unlocked object-unlocked-symbolic", stroke("M14 29H50V53H14ZM22 29V22A10 10 0 0 1 40 16M32 37V45", 4.8)),
    status("system-shutdown system-shutdown-symbolic", POWER),
    status("system-reboot system-reboot-symbolic", REFRESH),
    status("system-suspend system-suspend-symbolic", MOON),
    status("system-log-out system-log-out-symbolic application-exit", stroke("M27 12H12V52H27M24 32H53M44 23L53 32L44 41", 4.8)),
    status("dialog-information dialog-information-symbolic", INFO),
    status("dialog-warning dialog-warning-symbolic data-warning emblem-warning", WARNING),
    status("dialog-error dialog-error-symbolic", ERROR),
    status("appointment-soon view-calendar calendar calendar-symbolic", CALENDAR),
    status("clock clock-symbolic", CLOCK),
    action("configure configure-symbolic settings-configure preferences-other", SETTINGS),
    action("list-add list-add-symbolic add edit-add plus", PLUS),
    action("list-remove list-remove-symbolic edit-remove minus", MINUS),
    action("window-close window-close-symbolic", WINDOW_CLOSE),
    action("dialog-cancel dialog-cancel-symbolic close dialog-close tab-close", CLOSE),
    action("dialog-ok dialog-ok-symbolic dialog-ok-apply dialog-ok-apply-symbolic checkmark", CHECK),
    action("go-previous go-previous-symbolic go-next-symbolic-rtl", CHEVRON_LEFT),
    action("go-next go-next-symbolic go-previous-symbolic-rtl", CHEVRON_RIGHT),
    action("go-down go-down-symbolic arrow-down expand-symbolic", CHEVRON_DOWN),
    action("go-up go-up-symbolic arrow-up collapse-symbolic", CHEVRON_UP),
    action("go-back go-back-symbolic arrow-left", BACK),
    action("go-forward go-forward-symbolic arrow-right", FORWARD),
    action("edit-copy edit-copy-symbolic", COPY),
    action("edit-cut edit-cut-symbolic", CUT),
    action("edit-paste edit-paste-symbolic", PASTE),
    action("edit-undo edit-undo-symbolic", UNDO),
    action("edit-redo edit-redo-symbolic", REDO),
    action("edit-delete edit-delete-symbolic edit-delete-remove delete delete-symbolic edit-clear-history", TRASH),
    action("view-refresh view-refresh-symbolic refresh", REFRESH),
    action("object-rotate-left object-rotate-left-symbolic", ROTATE),
    action("object-rotate-right object-rotate-right-symbolic", '<g transform="translate(64) scale(-1 1)">' + ROTATE + '</g>'),
    action("overflow-menu overflow-menu-symbolic view-more-horizontal", MORE),
    action("application-menu application-menu-symbolic open-menu-symbolic", MENU),
    action("view-grid view-grid-symbolic view-group-symbolic view-list-icons view-list-icons-symbolic", GRID),
    action("view-list-details view-list-details-symbolic view-list-text", LIST),
    action("edit-find edit-find-symbolic search search-symbolic", SEARCH),
    action("document-save document-save-symbolic document-save-as", SAVE),
    action("document-open document-open-symbolic", OPEN_FOLDER),
    action("document-new document-new-symbolic", DOCUMENT + '<g transform="translate(19 23) scale(.44)">' + PLUS + '</g>'),
    action("edit-rename edit-rename-symbolic document-edit document-edit-symbolic", EDIT),
    action("edit-clear edit-clear-symbolic edit-clear-locationbar-rtl edit-clear-locationbar-ltr", CLOSE),
    action("window-pin window-pin-symbolic", PIN),
    action("view-visible view-visible-symbolic show-background", VISIBLE),
    action("view-hidden view-hidden-symbolic", VISIBLE + SLASH),
    action("window-new window-new-symbolic tab-new tab-new-symbolic", MAXIMIZE + '<g transform="translate(18 18) scale(.44)">' + PLUS + '</g>'),
    action("window-maximize window-maximize-symbolic", WINDOW_MAXIMIZE),
    action("view-fullscreen view-fullscreen-symbolic", MAXIMIZE),
    action("window-restore window-restore-symbolic", WINDOW_RESTORE),
    action("view-restore", RESTORE),
    action("window-minimize window-minimize-symbolic", WINDOW_MINIMIZE),
    action("transform-move transform-move-symbolic", MOVE),
    action("transform-scale transform-scale-symbolic", CAPTURE),
    action("help-contents help-contents-symbolic help-about dialog-question", HELP),
    action("tools-report-bug tools-report-bug-symbolic", WARNING),
    action("download download-symbolic get-hot-new-stuff", DOWNLOAD),
    action("upload upload-symbolic document-send document-send-rtl", UPLOAD),
    action("media-playback-start media-playback-start-symbolic", ink("M20 12V52L53 32Z")),
    action("media-playback-pause media-playback-pause-symbolic", block(18, 13, 10, 38) + block(36, 13, 10, 38)),
    action("media-playback-stop media-playback-stop-symbolic process-stop", block(15, 15, 34, 34)),
    action("media-skip-forward media-skip-forward-symbolic", ink("M14 14V50L44 32Z") + block(45, 14, 6, 36)),
    action("media-skip-backward media-skip-backward-symbolic", ink("M50 14V50L20 32Z") + block(13, 14, 6, 36)),
    action("zoom-in zoom-in-symbolic", SEARCH + stroke("M28 19V35M20 27H36", 3.4)),
    action("zoom-out zoom-out-symbolic", SEARCH + stroke("M20 27H36", 3.4)),
    action("document-print document-print-symbolic", PRINTER),
    action("security-medium security-low", WARNING),
    action("speedometer-symbolic", stroke("M11 48A22 22 0 1 1 53 48ZM32 37L43 24", 4.5) + dot(32, 37, 3.5)),
    action("office-chart-line-symbolic office-chart-line", stroke("M11 12V51H54M18 40L30 29L40 34L51 18", 4.5)),
    action("view-process-system-symbolic view-process-system", CHIP),
    action("dialog-password dialog-password-symbolic", KEY),
    action("favorite favorites bookmark-new", ink("M32 52L13 34C2 22 16 12 25 20L32 27L39 20C49 12 62 22 51 34Z")),
    action("document-properties documentinfo", DOCUMENT + dot(31, 29, 2.5) + stroke("M31 36V46", 4.3)),
    action("view-split-left-right", MAXIMIZE + stroke("M32 11V53", 4.5)),
    action("view-split-top-bottom", MAXIMIZE + stroke("M11 32H53", 4.5)),
    action("bookmarks", BOOKMARK),
    action("bookmark-remove edit-delete-bookmark", BOOKMARK + stroke("M25 29H39", 4.4)),
    action("draw-freehand", stroke("M8 48C21 56 15 33 25 33C31 33 31 43 39 35L53 15M46 17L55 11L57 22", 4.7)),
    action("text-speak", SPEECH),
    action("tag", stroke("M10 13H33L55 35L35 55L10 30Z", 4.8) + dot(21, 24, 3)),
    action("starred-symbolic", STAR),
    action("zoom-fit-best", CAPTURE),
    action("zoom-original", stroke("M8 12H56V52H8ZM20 27L25 23V42M38 27L43 23V42", 4.7) + dot(32, 29, 1.8) + dot(32, 36, 1.8)),
    action("tab-detach", stroke("M52 38V53H11V15H26M29 34L53 10M37 10H53V26", 4.7)),
    action("view-preview", VISIBLE),
    action("view-presentation", DISPLAY + ink("M26 20V37L41 28Z")),
    action("document-share", SHARE),
    action("view-filter", stroke("M9 13H55L38 32V47L26 53V32Z", 4.8)),
    action("tools-check-spelling", stroke("M10 39L21 14H27L38 39M15 30H33M28 45L36 53L54 34", 4.8)),
    action("emblem-music-symbolic", MUSIC),
    mime("text-x-generic text-plain text-markdown text-x-log", TEXT),
    mime("application-pdf application-x-pdf", PDF),
    mime("application-epub+zip application-x-mobipocket-ebook", BOOK),
    mime("application-zip application-x-archive application-x-tar application-gzip application-x-7z-compressed application-x-rar", ARCHIVE),
    mime("application-json application-javascript text-x-script text-x-python text-x-c++src text-html text-xml", CODE),
    mime("image-x-generic image-png image-jpeg image-svg+xml image-webp", IMAGE),
    mime("audio-x-generic audio-mpeg audio-flac audio-ogg audio-wav", MUSIC),
    mime("video-x-generic video-mp4 video-webm video-x-matroska", VIDEO),
    mime("application-x-generic application-octet-stream application-x-executable", DOCUMENT),
    mime("x-office-document application-vnd.oasis.opendocument.text", TEXT),
    mime("x-office-spreadsheet application-vnd.oasis.opendocument.spreadsheet", DOCUMENT + stroke("M22 30H43V48H22ZM22 36H43M22 42H43M32 30V48", 2.7)),
    mime("x-office-presentation application-vnd.oasis.opendocument.presentation", DISPLAY),
]


def tray_variants():
    arcs = (stroke("M23 42Q32 35 41 42", 4.7), stroke("M15 34Q32 20 49 34", 4.7), stroke("M8 25Q32 5 56 25", 4.7))
    for level, active in (("00", 0), ("20", 1), ("25", 1), ("40", 1.5), ("50", 2), ("60", 2), ("75", 2.5), ("80", 2.5), ("100", 3)):
        paths = "".join(arc if active >= index + 1 else f'<g opacity="{.65 if active > index else .28}">{arc}</g>'
                        for index, arc in enumerate(arcs))
        names = (f"network-wireless-{level} network-wireless-{level}-symbolic "
                 f"network-wireless-connected-{level} network-wireless-connected-{level}-symbolic")
        if level == "00":
            names += " network-wireless-0 network-wireless-0-symbolic"
        yield status(names, paths + dot(32, 51, 3.5))
    for level, active in (("low", 1), ("medium", 2), ("high", 3)):
        yield status(f"audio-volume-{level} audio-volume-{level}-symbolic", VOLUME + "".join(VOLUME_WAVES[:active]))
        yield status(f"audio-volume-{level}-rtl audio-volume-{level}-symbolic-rtl",
                     '<g transform="translate(64) scale(-1 1)">' + VOLUME + "".join(VOLUME_WAVES[:active]) + '</g>')
    power_names = {0: "empty", 10: "caution", 20: "low", 70: "good", 100: "full"}
    for level in range(0, 101, 10):
        name = f"battery-{level:03d}"
        shape = BATTERY_FRAME + (block(13, 26, round(level / 3), 13) if level else "")
        names = f"{name} {name}-symbolic"
        charging = f"{name}-charging {name}-charging-symbolic"
        if level in power_names:
            alias = f"battery-{power_names[level]}"
            names += f" {alias} {alias}-symbolic"
            charging += f" {alias}-charging {alias}-charging-symbolic"
        if level == 70:
            charging += " battery-charging battery-charging-symbolic"
        yield status(names, shape)
        # Keep the charge indicator and the fill on separate rows at tray size.
        charge_level = block(13, 41, round(level / 3), 5, 1.5) if level else ""
        yield status(charging, CHARGING_BATTERY + charge_level)


CONTEXT_PATHS = {
    "Actions": "actions", "Applications": "apps", "Categories": "categories",
    "Devices": "devices", "MimeTypes": "mimetypes", "Places": "places", "Status": "status",
}
THEMES = (
    ("chengyu-ink", "Chengyu Ink", "澄屿墨色", "breeze", "#24221f"),
    ("chengyu-ink-dark", "Chengyu Ink Dark", "澄屿暖灰", "breeze-dark", "#f1e8d8"),
)


def svg(shape, foreground):
    # KIconLoader substitutes ColorScheme-Text. SVG loaders without KDE's
    # palette integration render the foreground from the theme instead.
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">\n'
        f'<style type="text/css" id="current-color-scheme">.ColorScheme-Text {{ color: {foreground}; }}</style>'
        f'<g class="ColorScheme-Text">{shape}</g>\n</svg>\n'
    )


def install(prefix):
    groups = defaultdict(list)
    known_names = set()
    for icon in (*ICONS, *tray_variants()):
        for name in icon.names:
            if name in known_names or not all(ch.isascii() and (ch.isalnum() or ch in "-+._") for ch in name):
                raise ValueError(f"Duplicate or invalid icon name: {name}")
            known_names.add(name)
        groups[icon.context].append(icon)

    # The desktop's own mark should also resolve with a third-party icon theme.
    # Hicolor's index is supplied by the system, alongside our installed assets.
    fallback = prefix / "share/icons/hicolor/scalable/apps/chengyu-launcher-symbolic.svg"
    fallback.parent.mkdir(parents=True, exist_ok=True)
    fallback.write_text(svg(SEAL, THEMES[0][-1]), encoding="utf-8")

    for theme, label, chinese_label, parent, foreground in THEMES:
        root = prefix / "share/icons" / theme
        sections = []
        paths = []
        rendered = {}
        for context, folder in CONTEXT_PATHS.items():
            for size, scale in ((16, 1), (24, 1), (16, 2), (24, 2), (48, 1)):
                scalable = size == 48
                resolution = "scalable" if scalable else f"{size}x{size}" + ("@2" if scale == 2 else "")
                directory = f"{resolution}/{folder}"
                paths.append(directory)
                target = root / directory
                target.mkdir(parents=True, exist_ok=True)
                info = [f"[{directory}]", f"Size={size}", f"Context={context}"]
                if scalable:
                    info += ["Type=Scalable", "MinSize=32", "MaxSize=512"]
                else:
                    info += ["Type=Fixed"]
                if scale == 2:
                    info += [f"Scale={scale}"]
                sections.append("\n".join(info))
                for icon in groups[context]:
                    shape = icon.large if icon.large and (scalable or size * scale >= 48) else icon.shape
                    for name in icon.names:
                        path = target / f"{name}.svg"
                        path.unlink(missing_ok=True)
                        if shape in rendered:
                            path.symlink_to(relpath(rendered[shape], path.parent))
                        else:
                            path.write_text(svg(shape, foreground), encoding="utf-8")
                            rendered[shape] = path

        ordinary = [directory for directory in paths if "@2" not in directory]
        scaled = [directory for directory in paths if "@2" in directory]
        theme_header = ["[Icon Theme]", f"Name={label}", f"Name[zh_CN]={chinese_label}",
                        "Comment=Chengyu monochrome ink icons", f"Inherits={parent},hicolor",
                        "Example=chengyu-launcher", "FollowsColorScheme=true",
                        "Directories=" + ",".join(ordinary), "ScaledDirectories=" + ",".join(scaled)]
        (root / "index.theme").write_text("\n\n".join(["\n".join(theme_header), *sections]) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    install(parser.parse_args().prefix)
