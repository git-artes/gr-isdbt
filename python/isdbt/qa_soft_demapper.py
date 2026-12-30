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

MODE = 3
CARRIERS = 96 << (MODE - 1)     # of data in a segment


class qa_soft_demapper(gr_unittest.TestCase):

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

    def soft(self, points, gains, first, segments, constellation_size):
        demapper = isdbt.soft_demapper(MODE, first, segments, constellation_size)
        for i, x in enumerate((points, gains)):
            self.tb.connect(blocks.vector_source_c(x.tolist(), False, 13*CARRIERS), (demapper, i))
        dst = blocks.vector_sink_b(int(np.log2(constellation_size)))
        self.tb.connect(demapper, dst)
        self.tb.run()
        return np.array(dst.data(), np.uint8).view(np.int8).reshape(-1, int(np.log2(constellation_size)))

    def test_001_signs(self):
        """ The signs are the bits that symbol_demapper and bit_deinterleaver give, for a layer that starts at segment 1. """
        rng = np.random.RandomState(1)
        for constellation_size in (4, 16, 64):
            with self.subTest(constellation_size=constellation_size):
                self.tb = gr.top_block()
                points = 0.7*(rng.randn(12*13*CARRIERS) + 1j*rng.randn(12*13*CARRIERS))
                hard = isdbt.symbol_demapper(MODE, 1, 4, 12, constellation_size, 0, 4)
                dst = blocks.vector_sink_b()
                self.tb.connect(blocks.vector_source_c(points.tolist(), False, 13*CARRIERS), hard)
                self.tb.connect((hard, 1), isdbt.bit_deinterleaver(MODE, 12, constellation_size), dst)
                for i in (0, 2):
                    self.tb.connect((hard, i), blocks.null_sink(CARRIERS))
                soft = self.soft(points, np.ones(len(points)), 1, 12, constellation_size)
                m = soft.shape[1]
                bits = (np.array(dst.data())[:, None] >> np.arange(m)[::-1]) & 1
                n = min(len(soft), len(bits))
                self.assertGreater(n, 11*12*CARRIERS)
                # the interleaver has nothing for the first 120 carriers, and 0 has no sign
                differ = ((soft[120:n] < 0) != (bits[120:n] == 1)) & (soft[120:n] != 0)
                self.assertEqual(int(np.sum(differ)), 0)

    def test_002_weight(self):
        """ A carrier with a tenth of the amplitude counts a hundred times less, and one without any not at all. """
        points = np.full(4*13*CARRIERS, (1 + 1j)*np.sqrt(0.5))
        gains = np.ones(len(points))
        gains[1::4] = 0.1
        gains[2::4] = 0
        # QPSK: the first bit is delayed by 120 carriers, a multiple of 4, the second one not at all
        soft = self.soft(points, gains, 0, 13, 4)[120:].astype(int)
        self.assertGreater(soft[0::4].min(), 20)
        self.assertLessEqual(np.abs(soft[1::4]).max(), 1)
        self.assertEqual(np.abs(soft[2::4]).max(), 0)


if __name__ == '__main__':
    gr_unittest.run(qa_soft_demapper)
