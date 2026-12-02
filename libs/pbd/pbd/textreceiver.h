/*
 * Copyright (C) 1998-2015 Paul Davis <paul@linuxaudiosystems.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#pragma once

#include <string>

#include "pbd/libpbd_visibility.h"
#include "receiver.h"

/* Windows-only libpbd omits this file; the test binary sets this. */
#if defined(PBD_TEXTRECEIVER_STATIC)
#define TEXTRECEIVER_API
#else
#define TEXTRECEIVER_API LIBPBD_API
#endif

class TEXTRECEIVER_API TextReceiver : public Receiver
{
  public:
	TextReceiver (const std::string &n);

  protected:
	void receive (Transmitter::Channel, const char *);

  private:
	std::string name;
};

#undef TEXTRECEIVER_API

