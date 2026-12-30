/*
 * Copyright (C) 2026 Airdour contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

/* Matches WasapiAudioPort::_buffer; open() refuses a larger period. */
static const uint32_t WASAPI_MAX_PERIOD_FRAMES = 8192;

/**
 * WASAPI I/O. COM lives behind _WIN32; other platforms keep stubs so the
 * headers parse.
 */
class WasapiIO
{
public:
	struct DeviceInfo {
		std::string id;   /* IMMDevice id (empty = default sentinel on stubs) */
		std::string name; /* friendly name shown in UI */
		bool        is_input;
		bool        is_output;
		bool        is_default_input;
		bool        is_default_output;
		bool        available;
	};

	WasapiIO ();
	~WasapiIO ();

	int enumerate_devices (std::vector<DeviceInfo>& devices);

	/** Resolve UI name or raw id to an IMMDevice id; empty string = system default. */
	std::string resolve_device_id (const std::string& name_or_id, bool want_input) const;

	/** Request exclusive-mode render on the next open(). */
	void set_exclusive (bool on) { _exclusive_requested = on; }
	bool exclusive_requested () const { return _exclusive_requested; }
	bool exclusive_active () const { return _exclusive_active; }

	/**
	 * Open render (+ optional capture). frames_per_period == 0 selects Auto.
	 * Exclusive event mode adopts GetBufferSize as the period and prerolls one
	 * silent buffer before Start.
	 */
	int open (const std::string& output_name_or_id,
	          const std::string& input_name_or_id,
	          float             sample_rate_hint,
	          uint32_t          frames_per_period);

	void close ();

	bool     is_open () const { return _open; }
	float    sample_rate () const { return _sample_rate; }
	uint32_t period_frames () const { return _period_frames; }
	uint32_t capture_channels () const { return _capture_channels; }
	uint32_t playback_channels () const { return _playback_channels; }
	uint32_t mix_bits () const { return _mix_bits; }
	bool     mix_is_float () const { return _mix_is_float; }
	uint32_t default_period_frames () const { return _default_period_frames; }
	uint32_t min_period_frames () const { return _min_period_frames; }

	/** GetStreamLatency at open, in frames; 0 if unavailable. */
	uint32_t measured_playback_latency_frames () const { return _measured_playback_latency; }
	uint32_t measured_capture_latency_frames () const { return _measured_capture_latency; }
	bool capture_rate_mismatch () const { return _capture_rate_mismatch; }
	bool capture_enabled () const { return _capture_channels > 0 && _open; }
	float capture_sample_rate () const { return _capture_sample_rate; }

	void recommended_buffer_sizes (std::vector<uint32_t>& sizes) const;

	/** @return 1 on event, 0 on timeout, <0 on error */
	int wait_for_period ();
	/** @return frames written into capture buffer, or <0 on error */
	int read_capture (float* interleaved_capture, uint32_t max_frames);
	/**
	 * Exclusive event mode writes the whole endpoint buffer.
	 * @return frames written, -2 if shared short write, <0 on hard error
	 */
	int write_playback (const float* interleaved_playback, uint32_t max_frames);

private:
	bool     _open;
	bool     _exclusive_requested;
	bool     _exclusive_active;
	float    _sample_rate;
	uint32_t _period_frames;
	uint32_t _default_period_frames;
	uint32_t _min_period_frames;
	uint32_t _capture_channels;
	uint32_t _playback_channels;
	uint32_t _mix_bits;
	bool     _mix_is_float;
	uint32_t _measured_playback_latency;
	uint32_t _measured_capture_latency;
	bool     _capture_rate_mismatch;
	float _capture_sample_rate; /* native capture mix rate (may ≠ _sample_rate) */
	double _cap_resample_phase; /* fractional read cursor in capture-rate samples */

	mutable std::vector<DeviceInfo> _cached_devices;

#ifdef _WIN32
	struct ComState;
	ComState* _com;
#endif
};
