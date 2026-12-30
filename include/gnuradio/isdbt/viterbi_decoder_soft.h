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

#ifndef INCLUDED_ISDBT_VITERBI_DECODER_SOFT_H
#define INCLUDED_ISDBT_VITERBI_DECODER_SOFT_H

#include <gnuradio/block.h>
#include <gnuradio/isdbt/api.h>

namespace gr {
  namespace isdbt {

    /*!
     * \brief Viterbi decoder for the soft decisions of soft_demapper.
     * \ingroup isdbt
     *
     * The output is the same as that of viterbi_decoder. The optional second output is the bit error rate before
     * decoding: the decoded bytes are encoded again and compared with the signs of the input.
     *
     * \param constellation_size 4, 16 or 64.
     * \param rate 0 to 4 for 1/2, 2/3, 3/4, 5/6 and 7/8.
     */
    class ISDBT_API viterbi_decoder_soft : virtual public gr::block
    {
     public:
      typedef std::shared_ptr<viterbi_decoder_soft> sptr;
      static sptr make(int constellation_size, int rate);
    };

  } // namespace isdbt
} // namespace gr

#endif /* INCLUDED_ISDBT_VITERBI_DECODER_SOFT_H */
