#!/usr/bin/env python
# -*- coding: utf-8 -*-
#  
# Copyright 2015, 2016, 2017, 2018, 2019, 2020, 2021
#   Federico "Larroca" La Rocca <flarroca@fing.edu.uy>
#   Pablo Belzarena 
#   Gabriel Gomez Sena 
#   Pablo Flores Guridi 
#   Victor Gonzalez Barbone
#
#   Instituto de Ingenieria Electrica, Facultad de Ingenieria,
#   Universidad de la Republica, Uruguay.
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

import numpy as np

from gnuradio import gr, gr_unittest
from gnuradio import blocks
import pmt
try:
    from gnuradio import isdbt
except ImportError:
    import isdbt_python as isdbt

# Which outputs of the mother code are transmitted (X1 Y1 X2 Y2 ...), and the length of the traceback in bytes
RATES = {0: ([1, 1], 5),
         1: ([1, 1, 0, 1], 9),
         2: ([1, 1, 0, 1, 1, 0], 10),
         3: ([1, 1, 0, 1, 1, 0, 0, 1, 1, 0], 15),
         4: ([1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0], 24)}


def encode(data, constellation_size, rate):
    """ Convolutional code (171, 133 in octal) and puncturing. One symbol per output byte. """
    bits = np.concatenate((np.zeros(6, int), np.unpackbits(np.array(data, np.uint8))))
    taps = lambda poly: sum(np.roll(bits, d)[6:] for d in range(7) if (poly >> (6 - d)) & 1) % 2
    coded = np.stack((taps(0o171), taps(0o133)), axis=1).reshape(-1)
    pattern = np.array(RATES[rate][0], bool)
    coded = coded[np.resize(pattern, len(coded))]
    m = int(np.log2(constellation_size))
    coded = coded[:len(coded)//m*m].reshape(-1, m)
    return (coded @ (1 << np.arange(m)[::-1])).astype(np.uint8).tolist()


class qa_viterbi_decoder(gr_unittest.TestCase):

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

    def add_decoder(self, data, constellation_size, rate, tags=()):
        src = blocks.vector_source_b(encode(data, constellation_size, rate), False, 1, tags)
        dec = isdbt.viterbi_decoder(constellation_size, rate)
        dst = blocks.vector_sink_b()
        self.tb.connect(src, dec, dst)
        return dec, dst

    def check(self, data, received, rate):
        # the last bytes stay in the decoder, waiting for the traceback, plus an incomplete block
        self.assertGreaterEqual(len(received), len(data) - RATES[rate][1] - 21)
        errors = int(np.sum(np.array(received) != np.array(data[:len(received)])))
        self.assertEqual(errors, 0, "%i of %i bytes are wrong" % (errors, len(received)))

    def test_001_two_decoders(self):
        """ Two decoders in the same flowgraph, as with layers A and B, must not disturb each other. """
        rng = np.random.RandomState(1)
        configs = ((4, 1), (64, 2))
        data = [rng.randint(0, 256, 1000000).tolist() for c in configs]
        sinks = [self.add_decoder(d, *c)[1] for d, c in zip(data, configs)]
        self.tb.run()
        for d, c, dst in zip(data, configs, sinks):
            self.check(d, dst.data(), c[1])

    def test_002_small_first_call(self):
        """ The first call may be asked for fewer bytes than the traceback needs. """
        for rate in RATES:
            for constellation_size in (4, 16, 64):
                with self.subTest(rate=rate, constellation_size=constellation_size):
                    self.tb = gr.top_block()
                    data = np.random.RandomState(2).randint(0, 256, 5000).tolist()
                    dec, dst = self.add_decoder(data, constellation_size, rate)
                    dec.set_max_noutput_items(dec.output_multiple())
                    self.tb.run()
                    self.check(data, dst.data(), rate)

    def test_003_frame_begin(self):
        """ frame_begin has to stay at the same byte, also when it comes in the first call. """
        data = np.random.RandomState(3).randint(0, 256, 50000).tolist()
        tags = [gr.tag_utils.python_to_tag((byte*8*4//3//6, pmt.intern("frame_begin"), pmt.PMT_T, pmt.PMT_NIL)) for byte in (0, 45000)]
        dec, dst = self.add_decoder(data, 64, 2, tags)
        self.tb.run()
        self.check(data, dst.data(), 2)
        self.assertEqual([t.offset for t in dst.tags()], [0, 45000])

if __name__ == '__main__':
    gr_unittest.run(qa_viterbi_decoder)
