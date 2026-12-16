#pragma once

#include "AudioContextProxy.h"
#include "micromsg/nodemanager.h"

// Connect the same UI and audio message paths in the plug-in and offline editor tests.
inline void connectControllers(micromsg::NodeManager<NodeTypes>& bus,
                               AudioContextProxy& proxy, AudioController& audio) {
	bus.addCall<calls::LoadRom>(4);
	bus.addCall<calls::SwapSystem>(4);
	bus.addCall<calls::TakeSystem>(4);
	bus.addCall<calls::DuplicateSystem>(1);
	bus.addCall<calls::ResetSystem>(4);
	bus.addCall<calls::TransmitVideo>(16);
	bus.addCall<calls::UpdateProjectSettings>(4);
	bus.addCall<calls::UpdateSystemSettings>(4);
	bus.addCall<calls::PressButtons>(32);
	bus.addCall<calls::FetchState>(4);
	bus.addCall<calls::ContextMenuResult>(1);
	bus.addCall<calls::SwapLuaContext>(4);
	bus.addCall<calls::SetActive>(4);
	bus.addCall<calls::SetRom>(4);
	bus.addCall<calls::SetSram>(4);
	bus.addCall<calls::SetState>(4);
	bus.addCall<calls::EnableRendering>(1);
	bus.addCall<calls::SramChanged>(4);

	proxy.setNode(bus.createNode(NodeTypes::Ui, { NodeTypes::Audio }));
	audio.setNode(bus.createNode(NodeTypes::Audio, { NodeTypes::Ui }));

	bus.start();
}
