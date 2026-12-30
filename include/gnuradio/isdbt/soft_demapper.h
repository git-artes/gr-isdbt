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

#ifndef INCLUDED_ISDBT_SOFT_DEMAPPER_H
#define INCLUDED_ISDBT_SOFT_DEMAPPER_H

#include <gnuradio/block.h>
#include <gnuradio/isdbt/api.h>

namespace gr {
  namespace isdbt {

    /*!
     * \brief Soft decisions for one layer, weighted with the gain of each carrier. It also undoes the bit interleaver.
     * \ingroup isdbt
     *
     * Use it with viterbi_decoder_soft, in place of symbol_demapper and bit_deinterleaver.
     *
     * Input 0 has the equalized data carriers and input 1 the channel gain on each of them. Both come from tmcc_decoder and
     * must have passed the same frequency and time deinterleavers: use a second pair of these for the gains.
     *
     * The output has one item for each carrier: a signed byte for each bit, the first bit of the code first. Positive
     * means 0, negative means 1, and 0 means that nothing is known.
     *
     * The noise is taken as equal on all carriers and constant in time, so a carrier or a moment with little signal
     * counts less. The scale follows the average power slowly, over about 500 symbols.
     *
     * \param mode The transmission mode (either 1, 2 or 3).
     * \param first_segment Where the layer starts, after the deinterleavers. 0 for layer A.
     * \param segments The number of segments of the layer.
     * \param constellation_size 4, 16 or 64.
     */
    class ISDBT_API soft_demapper : virtual public gr::block
    {
     public:
      typedef std::shared_ptr<soft_demapper> sptr;
      static sptr make(int mode, int first_segment, int segments, int constellation_size);
    };

  } // namespace isdbt
} // namespace gr

#endif /* INCLUDED_ISDBT_SOFT_DEMAPPER_H */
