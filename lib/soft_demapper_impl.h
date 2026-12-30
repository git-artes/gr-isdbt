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

#ifndef INCLUDED_ISDBT_SOFT_DEMAPPER_IMPL_H
#define INCLUDED_ISDBT_SOFT_DEMAPPER_IMPL_H

#include <gnuradio/isdbt/soft_demapper.h>
#include <vector>

namespace gr {
    namespace isdbt {

        class soft_demapper_impl : public soft_demapper
        {
            private:
                static const int d_max_delay = 120; // of the bit interleaver, in carriers
                int d_bits, d_first, d_carriers;
                float d_step;              // half the distance between two points
                float d_power;             // average power gain of the channel
                std::vector<signed char> d_past; // soft bits of the last carriers, newest at the end

                // distances of one axis to the nearest point with a 1 and with a 0, subtracted, for each of its bits
                void axis(float x, float weight, signed char * out) const;

            public:
                soft_demapper_impl(int mode, int first_segment, int segments, int constellation_size);
                void forecast(int noutput_items, gr_vector_int &ninput_items_required);
                int general_work(int noutput_items, gr_vector_int &ninput_items,
                        gr_vector_const_void_star &input_items, gr_vector_void_star &output_items);
        };

    } // namespace isdbt
} // namespace gr

#endif /* INCLUDED_ISDBT_SOFT_DEMAPPER_IMPL_H */
