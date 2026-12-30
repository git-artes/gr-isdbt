/* -*- c++ -*- */
/*
 * Copyright 2026 gr-isdbt contributors
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 *
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "soft_demapper_impl.h"
#include <gnuradio/io_signature.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gr {
    namespace isdbt {

        soft_demapper::sptr
            soft_demapper::make(int mode, int first_segment, int segments, int constellation_size)
            {
                return gnuradio::get_initial_sptr
                    (new soft_demapper_impl(mode, first_segment, segments, constellation_size));
            }

        static int bits_of(int constellation_size)
        {
            switch (constellation_size) {
                case 4: return 2;
                case 16: return 4;
                case 64: return 6;
            }
            throw std::invalid_argument("constellation_size must be 4, 16 or 64");
        }

        soft_demapper_impl::soft_demapper_impl(int mode, int first_segment, int segments, int constellation_size)
            : gr::block("soft_demapper",
                    gr::io_signature::make(2, 2, sizeof(gr_complex) * 13 * (96 << (mode-1))),
                    gr::io_signature::make(1, 1, bits_of(constellation_size))),
            d_bits(bits_of(constellation_size)), d_first(first_segment * (96 << (mode-1))), d_carriers(segments * (96 << (mode-1))),
            d_step(constellation_size == 4 ? std::sqrt(0.5f) : constellation_size == 16 ? std::sqrt(0.1f) : std::sqrt(1.0f/42)),
            d_power(0), d_past(d_max_delay * d_bits, 0)
        {
            if (mode < 1 || mode > 3 || first_segment < 0 || segments < 1 || first_segment + segments > 13)
                throw std::invalid_argument("bad mode or segments");
            set_relative_rate(d_carriers, 1);
            set_output_multiple(d_carriers);
            // one symbol in, d_carriers items out
            set_tag_propagation_policy(TPP_ALL_TO_ALL);
        }

        void
            soft_demapper_impl::forecast (int noutput_items, gr_vector_int &ninput_items_required)
            {
                for (auto & n : ninput_items_required) n = noutput_items / d_carriers;
            }

        inline void soft_demapper_impl::axis(float x, float weight, signed char * out) const
        {
            // In units of half the distance between two points. The bits are, as in symbol_demapper: negative; the inner
            // half; and for 64-QAM the middle pair of points on each side. For a Gray code the difference of the squared
            // distances to the nearest 0 and the nearest 1 is made of straight lines (max-log).
            x /= d_step;
            float a = std::fabs(x);
            float d[3];
            if (d_bits == 2) {
                d[0] = 4*x;
            } else if (d_bits == 4) {
                d[0] = a <= 2 ? 4*x : std::copysign(8*a - 8, x);
                d[1] = 4*(a - 2);
            } else {
                d[0] = std::copysign(a <= 2 ? 4*a : a <= 4 ? 8*a - 8 : a <= 6 ? 12*a - 24 : 16*a - 48, x);
                d[1] = a <= 2 ? 8*a - 24 : a <= 6 ? 4*a - 16 : 8*a - 40;
                d[2] = a <= 4 ? 8 - 4*a : 4*a - 24;
            }
            // The nearest point without noise is at 4 to 60 here. Three times 4 in 8 bits leaves room for strong carriers, and
            // for 64-QAM still steps much smaller than the noise that the code can take.
            for (int b = 0; b < d_bits/2; b++)
                out[2*b] = (signed char)std::lrint(std::max(-127.0f, std::min(127.0f, d[b]*weight)));
        }

        int
            soft_demapper_impl::general_work (int noutput_items, gr_vector_int &ninput_items,
                    gr_vector_const_void_star &input_items, gr_vector_void_star &output_items)
            {
                const gr_complex *in = (const gr_complex *) input_items[0];
                const gr_complex *gain = (const gr_complex *) input_items[1];
                signed char *out = (signed char *) output_items[0];
                const int total = input_signature()->sizeof_stream_item(0) / sizeof(gr_complex);
                const int symbols = std::min(noutput_items / d_carriers, std::min(ninput_items[0], ninput_items[1]));
                const int past = d_max_delay * d_bits;
                // Bit b, counted from the most significant one, waits for delay[b] carriers, as in bit_deinterleaver
                int delay[6];
                for (int b = 0; b < d_bits; b++) delay[b] = d_max_delay / (d_bits-1) * (d_bits-1-b);

                d_past.resize(past + d_carriers * d_bits);
                for (int i = 0; i < symbols; i++) {
                    const gr_complex * z = &in[i*total + d_first];
                    const gr_complex * g = &gain[i*total + d_first];
                    float power = 0;
                    for (int c = 0; c < d_carriers; c++) power += std::norm(g[c]);
                    power /= d_carriers;
                    if (!std::isfinite(power)) power = 0;
                    d_power = d_power <= 0 ? power : d_power + (power - d_power)/512;
                    const float scale = d_power > 0 ? 6.0f/d_power : 0;

                    signed char * now = &d_past[past];
                    for (int c = 0; c < d_carriers; c++) {
                        float weight = std::norm(g[c])*scale;
                        float re = z[c].real(), im = z[c].imag();
                        if (!(std::isfinite(weight) && std::isfinite(re) && std::isfinite(im))) weight = re = im = 0;
                        axis(re, weight, &now[c*d_bits]);
                        axis(im, weight, &now[c*d_bits + 1]);
                    }
                    for (int c = 0; c < d_carriers; c++)
                        for (int b = 0; b < d_bits; b++)
                            *out++ = now[(c - delay[b])*d_bits + b];
                    std::copy(d_past.end() - past, d_past.end(), d_past.begin());
                }
                consume_each(symbols);
                return symbols * d_carriers;
            }

    } /* namespace isdbt */
} /* namespace gr */
