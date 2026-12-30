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
#

import numpy as np

from gnuradio import gr, gr_unittest
from gnuradio import blocks, digital, fft
from gnuradio.fft import window
try:
    from gnuradio import isdbt
except ImportError:
    import isdbt_python as isdbt

# Mode 3, guard interval 1/16
FFT, CP = 8192, 512
ACTIVE, DATA = 5617, 4992
FIRST = 1288                # active carrier in the FFT
SYMBOL = FFT + CP


def make_signal(symbols):
    """ Random 64QAM points through the blocks of the transmitter. Gives the active carriers and the samples. """
    rng = np.random.RandomState(1)
    levels = np.arange(-7, 8, 2)/np.sqrt(42)
    data = (rng.choice(levels, symbols*DATA) + 1j*rng.choice(levels, symbols*DATA)).astype(np.complex64)
    tb = gr.top_block()
    tmcc = isdbt.tmcc_encoder(3, False, 64, 4, 4, 2, 0, 0, 2, 0, 0, 13, 0, 0)
    carriers, samples = blocks.vector_sink_c(FFT), blocks.vector_sink_c()
    tb.connect(blocks.vector_source_c(data, False, DATA), isdbt.pilot_signals(3), tmcc,
               fft.fft_vcc(FFT, False, window.rectangular(FFT), True, 1),
               digital.ofdm_cyclic_prefixer(FFT, SYMBOL, 0, ''), samples)
    tb.connect(tmcc, carriers)
    tb.run()
    x = np.array(samples.data(), np.complex64)
    sent = np.array(carriers.data(), np.complex64).reshape(-1, FFT)[:, FIRST:FIRST + ACTIVE]
    return sent, x/np.sqrt(np.mean(np.abs(x)**2))


def noise(samples, seed):
    """ White, with a power of 1 """
    rng = np.random.RandomState(seed)
    return np.sqrt(0.5)*(rng.randn(samples) + 1j*rng.randn(samples))


def channel(x, echo=None, snr=None, offset=0.0, seed=1):
    """ An echo (complex gain, delay in samples), a frequency offset in carriers, and noise (SNR in dB within the signal) """
    y = x.astype(np.complex128)
    if echo is not None:
        gain, delay = echo
        y[delay:] += gain*x[:-delay]
        y /= np.sqrt(1 + abs(gain)**2)
    y *= np.exp(2j*np.pi*offset*np.arange(len(y))/FFT)
    if snr is not None:
        y += 10**(-snr/20)*np.sqrt(FFT/ACTIVE)*noise(len(y), seed)
    return y


class qa_ofdm_synchronization(gr_unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.sent, cls.samples = make_signal(200)

    def setUp(self):
        self.tb = gr.top_block()

    def tearDown(self):
        self.tb = None

    def receive(self, samples):
        """ For each symbol that comes out: which of the sent ones it is, and its modulation error ratio in dB """
        self.tb = gr.top_block()
        dst = blocks.vector_sink_c(ACTIVE)
        self.tb.connect(blocks.vector_source_c(samples.astype(np.complex64), False),
                        isdbt.ofdm_synchronization(3, CP/FFT, False), dst)
        self.tb.run()
        z = np.array(dst.data(), np.complex64).reshape(-1, ACTIVE)
        unit = lambda v: v/np.sqrt(np.sum(np.abs(v)**2, axis=1, keepdims=True) + 1e-20)
        which = np.argmax(np.abs(unit(z).conj() @ unit(self.sent).T), axis=1)
        sent = self.sent[which]
        error = np.mean(np.abs(z - sent)**2, axis=1)/np.mean(np.abs(sent)**2, axis=1)
        return which, -10*np.log10(error + 1e-12)

    def test_004_lock_with_strong_echo(self):
        """ An echo as strong as the signal, 163 or 341 samples late (20 or 42 us). Starts at any place have to lock. This
        looks only at the order of the symbols: the points are poor where the two paths cancel. """
        rng = np.random.RandomState(5)
        for delay in (163, 341):
            for start in range(6):
                with self.subTest(delay=delay, start=start):
                    at = rng.randint(0, 150*SYMBOL)
                    echo = (np.exp(2j*np.pi*rng.rand()), delay)
                    which, _ = self.receive(channel(self.samples[at:at + 50*SYMBOL], echo, 30, rng.uniform(-3, 3), start))
                    self.assertGreater(len(which), 40)
                    self.assertTrue(np.all(np.diff(which[15:]) == 1))

    def test_001_noise(self):
        """ Noise and a frequency offset, no echo """
        which, mer = self.receive(channel(self.samples[:60*SYMBOL], snr=30, offset=2.3))
        self.assertGreater(len(which), 50)
        self.assertTrue(np.all(np.diff(which[5:]) == 1))
        self.assertGreater(np.min(mer[5:]), 20)

    def test_002_dropout(self):
        """ The signal goes away for 90 symbols, and there is only noise. It has to be found again. """
        for seed in range(6):
            with self.subTest(seed=seed):
                before = channel(self.samples[:40*SYMBOL], snr=26, offset=1.3, seed=seed)
                gap = 0.4*noise(90*SYMBOL - 1000*seed, 10 + seed)
                after = channel(self.samples[40*SYMBOL:120*SYMBOL], snr=26, offset=1.3, seed=50 + seed)
                which, mer = self.receive(np.concatenate((before, gap, after)))
                self.assertTrue(np.all(np.diff(which[-40:]) == 1))
                self.assertGreater(np.min(mer[-40:]), 20)


if __name__ == '__main__':
    gr_unittest.run(qa_ofdm_synchronization)
