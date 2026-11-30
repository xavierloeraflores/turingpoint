"""Plan of the eroded wash, shared by terrain tessellation and survey textures."""
import math


def channel_x(y, sin=math.sin):
    return -8.35 + 1.39 * (y + 9) + .34 * sin(y * .83)


def bed(x, y, sin=math.sin):
    width = 1.43 + .19 * sin(y * 1.84) + .13 * sin(y * 3.27)
    return ((x - channel_x(y, sin)) / width) ** 2 + ((y + 9.1) / 4.35) ** 2
