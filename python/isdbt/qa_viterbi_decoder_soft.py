#!/usr/bin/env python
# -*- coding: utf-8 -*-
#
# Copyright 2026 gr-isdbt contributors
#
# This is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3, or (at your option)
# any later version.
#
# This software is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this software; see the file COPYING.  If not, write to
# the Free Software Foundation, Inc., 51 Franklin Street,
# Boston, MA 02110-1301, USA.
#
#

import numpy as np

from gnuradio import gr, gr_unittest
from gnuradio import blocks
import pmt
try:
    from gnuradio import isdbt
except ImportError:
    import isdbt_python as isdbt

# Which outputs of the mother code are transmitted (X1 Y1 X2 Y2 ...)
RATES = {0: [1, 1],
         1: [1, 1, 0, 1],
         2: [1, 1, 0, 1, 1, 0],
         3: [1, 1, 0, 1, 1, 0, 0, 1, 1, 0],
         4: [1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0]}


def encode(data, constellation_size, rate):
    """ Convolutional code (171, 133 in octal) and puncturing. A whole number of symbols, one bit per item. """
    bits = np.concatenate((np.zeros(6, int), np.unpackbits(np.array(data, np.uint8))))
    taps = lambda poly: sum(np.roll(bits, d)[6:] for d in range(7) if (poly >> (6 - d)) & 1) % 2
    coded = np.stack((taps(0o171), taps(0o133)), axis=1).reshape(-1)
    coded = coded[np.resize(np.array(RATES[rate], bool), len(coded))]
    m = int(np.log2(constellation_size))
    return coded[:len(coded)//m*m]


def tag(offset, key):
    return gr.tag_utils.python_to_tag((offset, pmt.intern(key), pmt.PMT_T, pmt.PMT_NIL))


class qa_viterbi_decoder_soft(gr_unittest.TestCase):

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

    def add_decoder(self, soft, constellation_size, rate, tags=()):
        m = int(np.log2(constellation_size))
        src = blocks.vector_source_b(soft.astype(np.int8).view(np.uint8).tolist(), False, m, tags)
        dec = isdbt.viterbi_decoder_soft(constellation_size, rate)
        dst = blocks.vector_sink_b()
        self.tb.connect(src, dec, dst)
        return dec, dst

    def check(self, data, received, rate):
        # the last blocks of 24 code words stay in the decoder, waiting for the traceback, plus an incomplete one
        block = 3*len(RATES[rate])//2
        waiting = ((192 + 8*block - 1)//(8*block) + 1)*block
        self.assertGreaterEqual(len(received), len(data) - waiting)
        errors = int(np.sum(np.array(received) != np.array(data[:len(received)])))
        self.assertEqual(errors, 0, "%i of %i bytes are wrong" % (errors, len(received)))

    def test_001_noise(self):
        """ Without noise, and with noise that turns about one bit in 2300. """
        rng = np.random.RandomState(1)
        for rate in RATES:
            for constellation_size in (4, 16, 64):
                for sigma in (0, 18):
                    with self.subTest(rate=rate, constellation_size=constellation_size, sigma=sigma):
                        self.tb = gr.top_block()
                        data = rng.randint(0, 256, 10000).tolist()
                        coded = encode(data, constellation_size, rate)
                        soft = np.clip(np.rint(60 - 120*coded + sigma*rng.randn(len(coded))), -127, 127)
                        dst = self.add_decoder(soft, constellation_size, rate)[1]
                        self.tb.run()
                        self.check(data, dst.data(), rate)

    def test_002_unknown_bits(self):
        """ One bit in five unknown, and marked as such, is no problem at 1/2. The same bits as wrong decisions would be. """
        rng = np.random.RandomState(2)
        data = rng.randint(0, 256, 10000).tolist()
        soft = 60 - 120*encode(data, 64, 0)
        soft[rng.rand(len(soft)) < 0.2] = 0
        dst = self.add_decoder(soft, 64, 0)[1]
        self.tb.run()
        self.check(data, dst.data(), 0)

    def test_003_two_decoders(self):
        """ Two decoders in the same flowgraph, as with layers A and B, must not disturb each other. """
        rng = np.random.RandomState(3)
        configs = ((4, 1), (64, 2))
        data = [rng.randint(0, 256, 300000).tolist() for c in configs]
        sinks = [self.add_decoder(60 - 120*encode(d, *c), *c)[1] for d, c in zip(data, configs)]
        self.tb.run()
        for d, c, dst in zip(data, configs, sinks):
            self.check(d, dst.data(), c[1])

    def test_004_tags(self):
        """ What comes before resync is dropped, and frame_begin stays at the same byte. """
        rng = np.random.RandomState(4)
        data = rng.randint(0, 256, 50000).tolist()
        before = 1001
        soft = np.concatenate((rng.randint(-127, 128, 6*before), 60 - 120*encode(data, 64, 2)))
        tags = [tag(before, "resync")] + [tag(before + byte*8*4//3//6, "frame_begin") for byte in (0, 45000)]
        dst = self.add_decoder(soft, 64, 2, tags)[1]
        self.tb.run()
        self.check(data, dst.data(), 2)
        self.assertEqual([t.offset for t in dst.tags()], [0, 45000])


if __name__ == '__main__':
    gr_unittest.run(qa_viterbi_decoder_soft)
