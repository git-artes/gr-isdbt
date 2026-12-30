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

#include "viterbi_decoder_soft_impl.h"
#include <gnuradio/io_signature.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace gr {
    namespace isdbt {

        // Which bits of the mother code are sent, X and Y in turn
        static const unsigned char puncture[5][14] = {
            { 1, 1 }, { 1, 1, 0, 1 }, { 1, 1, 0, 1, 1, 0 }, { 1, 1, 0, 1, 1, 0, 0, 1, 1, 0 },
            { 1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0 } };
        static const int rates[5][2] = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
        // 171 and 133 octal with the newest bit lowest, which is how the states are numbered here
        static const unsigned G1 = 0x4f, G2 = 0x6d;

        static inline int parity(unsigned v) { v ^= v >> 4; v ^= v >> 2; return (v ^ (v >> 1)) & 1; }

        viterbi_decoder_soft::sptr viterbi_decoder_soft::make(int constellation_size, int rate)
        {
            return gnuradio::get_initial_sptr(new viterbi_decoder_soft_impl(constellation_size, rate));
        }

        static int symbol_bits(int constellation_size, int rate)
        {
            if (rate < 0 || rate > 4) throw std::invalid_argument("rate must be 0 to 4");
            switch (constellation_size) {
                case 4: return 2;
                case 16: return 4;
                case 64: return 6;
            }
            throw std::invalid_argument("constellation_size must be 4, 16 or 64");
        }

        viterbi_decoder_soft_impl::viterbi_decoder_soft_impl(int constellation_size, int rate)
            : block("viterbi_decoder_soft",
                    io_signature::make(1, 1, symbol_bits(constellation_size, rate)),
                    io_signature::make2(1, 2, sizeof(unsigned char), sizeof(float))),
            d_k(rates[rate][0]), d_n(rates[rate][1]), d_m(symbol_bits(constellation_size, rate)),
            d_puncture(puncture[rate]), d_steps(d_block*d_k), d_ber(0.5)
        {
            // Weaker codes need to look further. 192 steps are what viterbi_decoder uses for 7/8
            d_wait = (192 + d_steps - 1) / d_steps;
            d_choice.resize((d_wait + 1)*d_steps*64);
            d_soft.resize((d_wait + 1)*d_steps*2);
            for (int i = 0; i < 32; i++) {
                d_out0[i] = parity((i << 1) & G1);
                d_out1[i] = parity((i << 1) & G2);
            }
            set_output_multiple(d_steps/8);
            set_relative_rate(d_m*d_k, 8*d_n);
            set_tag_propagation_policy(TPP_DONT);
            restart();
        }

        void viterbi_decoder_soft_impl::restart()
        {
            std::memset(d_metric, 0, sizeof(d_metric));
            d_filled = d_at = 0;
            d_encoder = d_known = 0;
            d_frames.clear();
        }

        void viterbi_decoder_soft_impl::forecast(int noutput_items, gr_vector_int &ninput_items_required)
        {
            ninput_items_required[0] = noutput_items*8*d_n/(d_k*d_m);
        }

        // Adds, compares and selects for one block of input
        void viterbi_decoder_soft_impl::step_block(const signed char * in)
        {
            signed char * soft = &d_soft[d_at*d_steps*2];
            unsigned char * choice = &d_choice[d_at*d_steps*64];
            for (int i = 0; i < 2*d_steps; i++) soft[i] = d_puncture[i % (2*d_k)] ? *in++ : 0;

            for (int t = 0; t < d_steps; t++, choice += 64) {
                // Both polynomials contain the oldest and the newest bit. So from state i with a 0 and from state i+32 with a 1
                // the code bits are the same, and in the other two cases both are inverted.
                const int16_t a = soft[2*t], b = soft[2*t + 1];
                int16_t gain[32], even[32], odd[32];
                unsigned char even_from[32], odd_from[32];
                for (int i = 0; i < 32; i++) gain[i] = (d_out0[i] ? -a : a) + (d_out1[i] ? -b : b);
                for (int i = 0; i < 32; i++) {
                    const int16_t p = d_metric[i] + gain[i], q = d_metric[i + 32] - gain[i];
                    even[i] = std::max(p, q);
                    even_from[i] = q > p;
                }
                for (int i = 0; i < 32; i++) {
                    const int16_t p = d_metric[i] - gain[i], q = d_metric[i + 32] + gain[i];
                    odd[i] = std::max(p, q);
                    odd_from[i] = q > p;
                }
                for (int i = 0; i < 32; i++) { d_metric[2*i] = even[i]; d_metric[2*i + 1] = odd[i]; }
                for (int i = 0; i < 32; i++) { choice[2*i] = even_from[i]; choice[2*i + 1] = odd_from[i]; }
                // A step adds at most 254 and the metrics lie within a few steps of each other
                if (t % 32 == 31) {
                    const int16_t best = *std::max_element(d_metric, d_metric + 64);
                    for (int i = 0; i < 64; i++) d_metric[i] -= best;
                }
            }
            for (int i = 0, best = *std::max_element(d_metric, d_metric + 64); i < 64; i++) d_metric[i] -= best;
            d_at = (d_at + 1) % (d_wait + 1);
        }

        // Follows the best path back through the whole ring and gives the oldest block
        void viterbi_decoder_soft_impl::trace(unsigned char * out, float * ber)
        {
            int state = std::max_element(d_metric, d_metric + 64) - d_metric;
            const int all = (d_wait + 1)*d_steps, start = d_at*d_steps;
            for (int t = all - 1; t >= d_steps; t--)
                state = (state >> 1) | (d_choice[((start + t) % all)*64 + state] << 5);
            std::memset(out, 0, d_steps/8);
            for (int t = d_steps - 1; t >= 0; t--) {
                out[t/8] |= (state & 1) << (7 - t%8);
                state = (state >> 1) | (d_choice[(start + t)*64 + state] << 5);
            }
            if (!ber) return;
            const signed char * soft = &d_soft[start*2];
            for (int t = 0; t < d_steps; t++) {
                d_encoder = ((d_encoder << 1) | ((out[t/8] >> (7 - t%8)) & 1)) & 0x7f;
                if (d_known < 6) { d_known++; }
                else {
                    const int x = parity(d_encoder & G1), y = parity(d_encoder & G2);
                    for (int i = 0; i < 2; i++) {
                        if (!d_puncture[(2*t + i) % (2*d_k)]) continue;
                        const int s = soft[2*t + i], bit = i ? y : x;
                        const float wrong = s == 0 ? 0.5f : (s < 0) != (bit == 1);
                        d_ber += (wrong - d_ber)*1e-6;
                    }
                }
                if (t % 8 == 7) ber[t/8] = d_ber;
            }
        }

        int viterbi_decoder_soft_impl::general_work(int noutput_items, gr_vector_int &ninput_items,
                gr_vector_const_void_star &input_items, gr_vector_void_star &output_items)
        {
            const signed char * in = (const signed char *) input_items[0];
            unsigned char * out = (unsigned char *) output_items[0];
            float * ber = output_items.size() > 1 ? (float *) output_items[1] : NULL;
            const int items = d_block*d_n/d_m;      // of input in a block
            const int bytes = d_steps/8;
            int blocks = std::min(noutput_items/bytes, ninput_items[0]/items);
            const uint64_t nread = nitems_read(0);

            // A new start of the signal is always at the start of a frame. Drop what comes before it.
            std::vector<tag_t> tags;
            get_tags_in_range(tags, 0, nread, nread + (uint64_t)blocks*items, pmt::string_to_symbol("resync"));
            if (!tags.empty()) {
                const int before = tags[0].offset - nread;
                if (before > 0 || tags.size() > 1) {
                    // what is still in the ring belongs to the old signal and is lost, as in viterbi_decoder
                    if (before > 0) { consume_each(before); return 0; }
                    blocks = std::min(blocks, std::max(1, (int)((tags[1].offset - nread)/items)));
                }
                restart();
            }

            int made = 0;
            get_tags_in_range(tags, 0, nread, nread + (uint64_t)blocks*items, pmt::string_to_symbol("frame_begin"));
            for (const auto & t : tags)
                d_frames.push_back(nitems_written(0) + d_filled*bytes + (t.offset - nread)*d_m*d_k/(8*d_n));
            for (int i = 0; i < blocks; i++) {
                step_block(&in[i*items*d_m]);
                if (d_filled < d_wait) d_filled++;
                else { trace(&out[made], ber ? &ber[made] : NULL); made += bytes; }
            }
            // d_frames counts from the first byte after a restart, whenever that comes out
            while (!d_frames.empty() && d_frames.front() < nitems_written(0) + made) {
                add_item_tag(0, d_frames.front(), pmt::string_to_symbol("frame_begin"), pmt::string_to_symbol("generated by the viterbi decoder"));
                d_frames.pop_front();
            }
            consume_each(blocks*items);
            return made;
        }

    } /* namespace isdbt */
} /* namespace gr */
