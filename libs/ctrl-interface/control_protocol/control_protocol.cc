/*
 * Copyright (C) 2006-2009 David Robillard <d@drobilla.net>
 * Copyright (C) 2006-2017 Paul Davis <paul@linuxaudiosystems.com>
 * Copyright (C) 2015-2016 Tim Mayberry <mojofunk@gmail.com>
 * Copyright (C) 2015-2017 Robin Gareus <robin@gareus.org>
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

#if defined COMPILER_MSVC && defined WAF_BUILD
#define NOMINMAX
#endif

#include "pbd/convert.h"
#include "pbd/error.h"
#include "pbd/pthread_utils.h"

#include "temporal/superclock.h"
#include "temporal/tempo.h"

#include "ardour/control_protocol_manager.h"
#include "ardour/session.h"
#include "ardour/selection.h"

#include "control_protocol/control_protocol.h"
#include "control_protocol/types_convert.h"

#include "pbd/i18n.h"

using namespace ARDOUR;
using namespace std;
using namespace PBD;

PBD::Signal<void()>       ControlProtocol::ZoomToSession;
PBD::Signal<void()>       ControlProtocol::ZoomOut;
PBD::Signal<void()>       ControlProtocol::ZoomIn;
PBD::Signal<void()>       ControlProtocol::Enter;
PBD::Signal<void()>       ControlProtocol::Undo;
PBD::Signal<void()>       ControlProtocol::Redo;
PBD::Signal<void(float)> ControlProtocol::ScrollTimeline;
PBD::Signal<void(uint32_t)> ControlProtocol::GotoView;
PBD::Signal<void()> ControlProtocol::CloseDialog;
PBD::Signal<void()> ControlProtocol::VerticalZoomInAll;
PBD::Signal<void()> ControlProtocol::VerticalZoomOutAll;
PBD::Signal<void()> ControlProtocol::VerticalZoomInSelected;
PBD::Signal<void()> ControlProtocol::VerticalZoomOutSelected;
PBD::Signal<void()>          ControlProtocol::StepTracksDown;
PBD::Signal<void()>          ControlProtocol::StepTracksUp;
PBD::Signal<void(std::weak_ptr<PluginInsert> )> ControlProtocol::PluginSelected;

StripableNotificationList ControlProtocol::_last_selected;
PBD::ScopedConnection ControlProtocol::selection_connection;
bool ControlProtocol::selection_connected = false;

const std::string ControlProtocol::state_node_name (X_("Protocol"));
ControlProtocol::ControlProtocol (Session& s, CPDeviceIdentifier const & di)
	: BasicUI (s)
	, surface_callback (nullptr)
	, cpdi (di)
	, glib_event_callback (std::bind (&ControlProtocol::event_loop_precall, this))
	, _active (false)
{
	if (!selection_connected) {
		/* this is all static, connect it only once (and early), for all ControlProtocols */
		ControlProtocolManager::StripableSelectionChanged.connect_same_thread (selection_connection, std::bind (&ControlProtocol::notify_stripable_selection_changed, _1));
		selection_connected = true;
	}
}

ControlProtocol::~ControlProtocol ()
{
}

void
ControlProtocol::event_loop_precall ()
{
	/* reload the thread-local ptr to the tempo map */
	Temporal::TempoMap::fetch ();
}

void
ControlProtocol::install_precall_handler (Glib::RefPtr<Glib::MainContext> context)
{
	glib_event_callback.attach (context);
}

int
ControlProtocol::set_active (bool yn)
{
	std::cerr << "CP " << cpdi << " set_active = " << yn << std::endl;
	_active = yn;
	return 0;
}

list<std::shared_ptr<Bundle> >
ControlProtocol::bundles ()
{
	return list<std::shared_ptr<Bundle> > ();
}

XMLNode&
ControlProtocol::get_state () const
{
	XMLNode* node = new XMLNode (state_node_name);
#if 0
	node->set_property ("name", _name);
	node->set_property ("device-name", _device_name);
	node->set_property ("feedback", get_feedback());
#endif
	return *node;
}

int
ControlProtocol::set_state (XMLNode const & node, int /* version */)
{
	bool feedback;
	if (node.get_property ("feedback", feedback)) {
		set_feedback (feedback);
	}

	return 0;
}

std::shared_ptr<Stripable>
ControlProtocol::first_selected_stripable () const
{
	return session->selection().first_selected_stripable ();
}

void
ControlProtocol::add_stripable_to_selection (std::shared_ptr<ARDOUR::Stripable> s)
{
	session->selection().select_stripable_and_maybe_group (s, SelectionAdd);
}

void
ControlProtocol::set_stripable_selection (std::shared_ptr<ARDOUR::Stripable> s)
{
	session->selection().select_stripable_and_maybe_group (s, SelectionSet);
}

void
ControlProtocol::toggle_stripable_selection (std::shared_ptr<ARDOUR::Stripable> s)
{
	session->selection().select_stripable_and_maybe_group (s, SelectionToggle);
}

void
ControlProtocol::remove_stripable_from_selection (std::shared_ptr<ARDOUR::Stripable> s)
{
	session->selection().select_stripable_and_maybe_group (s, SelectionRemove);
}

void
ControlProtocol::add_rid_to_selection (int rid)
{
	std::shared_ptr<Stripable> s = session->get_remote_nth_stripable (rid, PresentationInfo::MixerStripables);
	if (s) {
		session->selection().select_stripable_and_maybe_group (s, SelectionAdd);
	}
}

void
ControlProtocol::set_rid_selection (int rid)
{
	std::shared_ptr<Stripable> s = session->get_remote_nth_stripable (rid, PresentationInfo::MixerStripables);
	if (s) {
		session->selection().select_stripable_and_maybe_group (s, SelectionSet, true, true, 0);
	}
}

void
ControlProtocol::toggle_rid_selection (int rid)
{
	std::shared_ptr<Stripable> s = session->get_remote_nth_stripable (rid, PresentationInfo::MixerStripables);
	if (s) {
		session->selection().select_stripable_and_maybe_group (s, SelectionToggle);
	}
}

void
ControlProtocol::remove_rid_from_selection (int rid)
{
	std::shared_ptr<Stripable> s = session->get_remote_nth_stripable (rid, PresentationInfo::MixerStripables);
	if (s) {
		session->selection().select_stripable_and_maybe_group (s, SelectionRemove);
	}
}

void
ControlProtocol::clear_stripable_selection ()
{
	session->selection().clear_stripables ();
}

void
ControlProtocol::notify_stripable_selection_changed (StripableNotificationListPtr sp)
{
	_last_selected = *sp;
}

