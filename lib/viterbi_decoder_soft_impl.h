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

#ifndef INCLUDED_ISDBT_VITERBI_DECODER_SOFT_IMPL_H
#define INCLUDED_ISDBT_VITERBI_DECODER_SOFT_IMPL_H

#include <gnuradio/isdbt/viterbi_decoder_soft.h>
#include <cstdint>
#include <deque>
#include <vector>

namespace gr {
    namespace isdbt {

        class viterbi_decoder_soft_impl : public viterbi_decoder_soft
        {
            private:
                static const int d_block = 24;  // code words of n bits in a block, so that it has whole symbols and bytes
                int d_k, d_n, d_m;
                const unsigned char * d_puncture;
                int d_steps;                    // decoded bits in a block
                int d_wait;                     // blocks between a decision and the traceback that decides it
                int d_filled;                   // blocks since the start, up to d_wait
                int d_at;                       // next block in the ring
                int16_t d_metric[64];
                unsigned char d_out0[32], d_out1[32]; // code bits for state i, new bit 0
                std::vector<unsigned char> d_choice;  // 64 for each step, d_wait + 1 blocks
                std::vector<signed char> d_soft;      // depunctured input of the same blocks
                unsigned d_encoder;             // state of the encoder that counts errors
                int d_known;                    // decoded bits it has seen, up to 6
                double d_ber;
                std::deque<uint64_t> d_frames;  // frame starts that lie ahead in the output

                void restart();
                void step_block(const signed char * in);
                void trace(unsigned char * out, float * ber);

            public:
                viterbi_decoder_soft_impl(int constellation_size, int rate);
                void forecast(int noutput_items, gr_vector_int &ninput_items_required);
                int general_work(int noutput_items, gr_vector_int &ninput_items,
                        gr_vector_const_void_star &input_items, gr_vector_void_star &output_items);
        };

    } // namespace isdbt
} // namespace gr

#endif /* INCLUDED_ISDBT_VITERBI_DECODER_SOFT_IMPL_H */
