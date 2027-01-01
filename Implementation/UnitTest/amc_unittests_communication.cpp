/*++

Copyright (C) 2022 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
	* Redistributions of source code must retain the above copyright
	  notice, this list of conditions and the following disclaimer.
	* Redistributions in binary form must reproduce the above copyright
	  notice, this list of conditions and the following disclaimer in the
	  documentation and/or other materials provided with the distribution.
	* Neither the name of the Autodesk Inc. nor the
	  names of its contributors may be used to endorse or promote products
	  derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*/

#include "amc_unittests_environmentfixture.hpp"

#include "amc_unittests_loopback.hpp"
#include "libmcenv_modbustcpconnection.hpp"
#include "libmcenv_modbustcpdigitaliostatus.hpp"
#include "libmcenv_modbustcpregisterstatus.hpp"
#include "libmcenv_tcpipconnection.hpp"
#include "libmcenv_tcpippacket.hpp"

namespace AMCUnitTest {
	namespace {
		using Device = CLoopbackDevice;
		using TCP = LibMCEnv::Impl::CTCPIPConnection;
		using Modbus = LibMCEnv::Impl::CModbusTCPConnection;
		using Bits = LibMCEnv::Impl::CModbusTCPDigitalIOStatus;
		using Registers = LibMCEnv::Impl::CModbusTCPRegisterStatus;
		using Words = std::vector<uint16_t>;
		constexpr uint32_t timeout = 3000;

		Bytes packetData(LibMCEnv::Impl::ITCPIPPacket* packet)
		{
			Bytes bytes(packet->GetSize());
			packet->GetData(bytes.size(), nullptr, bytes.data());
			return bytes;
		}

		Bytes receive(LibMCEnv::Impl::ITCPIPConnection& client, uint32_t count)
		{
			return packetData(own(client.ReceiveFixedPacket(count, timeout)).get());
		}

		void sendBytes(LibMCEnv::Impl::ITCPIPConnection& client, const Bytes& data)
		{
			client.SendBuffer(data.size(), data.data());
		}

		Bytes payload(size_t size)
		{
			Bytes bytes(size);
			for (size_t i = 0; i < size; ++i)
				bytes[i] = static_cast<uint8_t>(i * 13 + i / 251);
			return bytes;
		}

		const Bytes readOne{3, 0, 7, 0, 1};
		const Bytes oneReply{3, 2, 0x12, 0x34};

		uint16_t readValue(LibMCEnv::Impl::IModbusTCPConnection& bus)
		{
			return own(bus.ReadHoldingRegisters(7, 1))->GetValue(0);
		}
	}

	class CTCPIPConnectionTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TCPIPConnection"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("TCPIdentity", "Expose the requested TCP endpoint and timeout", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				assertTrue(tcp.GetIPAddress() == Device::address && tcp.GetPort() == device.port());
				assertTrue(tcp.IsConnected() && tcp.GetTimeout() == timeout);
			});
			registerTest("ModbusIdentity", "Expose the requested Modbus endpoint and timeout", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				assertTrue(bus.GetIPAddress() == Device::address && bus.GetPort() == device.port());
				assertTrue(bus.IsConnected() && bus.GetTimeout() == timeout);
			});
			registerTest("TCPDisconnect", "Close the accepted socket and allow repeated disconnect", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				tcp.Disconnect();
				assertTrue(!tcp.IsConnected() && device.clientClosed());
			});
			registerTest("ModbusDisconnect", "Close the Modbus session and allow repeated disconnect", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				bus.Disconnect();
				bus.Disconnect();
				assertTrue(!bus.IsConnected() && device.clientClosed());
			});
			registerTest("TCPDestruction", "Release a connected TCP socket on destruction", mandatory, [this]() {
				Device device;
				{
					TCP client(Device::address, device.port(), timeout);
					device.acceptClient();
				}
				assertTrue(device.clientClosed());
			});
			registerTest("ModbusDestruction", "Release a connected Modbus socket on destruction", mandatory, [this]() {
				Device device;
				{
					Modbus client(Device::address, device.port(), timeout);
					device.acceptClient();
				}
				assertTrue(device.clientClosed());
			});
			registerTest("ReconnectLive", "Replace the current session when already connected", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Reconnect();
				assertTrue(device.clientClosed());
				device.acceptClient();
				device.sendBytes({7});
				assertTrue(receive(tcp, 1) == Bytes{7});
			});
			registerTest("ReconnectClosed", "Restore a disconnected session and retain metadata", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				tcp.Reconnect();
				device.acceptClient();
				assertTrue(tcp.IsConnected() && tcp.GetPort() == device.port() && tcp.GetTimeout() == timeout);
			});
			registerTest("ReconnectModbus", "Reconnect before reading a holding register", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				bus.Disconnect();
				bus.Reconnect();
				device.acceptClient();
				device.transact(readOne, oneReply, [&]() { assertTrue(readValue(bus) == 0x1234); });
			});
			registerTest("RepeatedSessions", "Close each old session before exchanging new data", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				for (uint8_t i = 0; i < 6; ++i) {
					tcp.Reconnect();
					assertTrue(device.clientClosed());
					device.acceptClient();
					sendBytes(tcp, {i});
					assertTrue(device.receiveBytes(1) == Bytes{i});
				}
			});
			registerTest("IndependentPorts", "Keep two devices and their connection state independent", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				Device other;
				TCP second(Device::address, other.port(), timeout);
				other.acceptClient();
				tcp.Disconnect();
				other.sendBytes({3});
				assertTrue(device.port() != other.port() && second.IsConnected() && receive(second, 1) == Bytes{3});
			});
			registerTest("TCPRefused", "Report a connection failure on a reserved nonlistening port", mandatory, [this]() {
				Device idle(false);
				expectSDKError(LIBMCENV_ERROR_COULDNOTCONNECT, [&]() { TCP(Device::address, idle.port(), timeout); });
			});
			registerTest("ModbusRefused", "Report a Modbus connection failure on a reserved nonlistening port", mandatory, [this]() {
				Device idle(false);
				expectSDKError(LIBMCENV_ERROR_COULDNOTCONNECT, [&]() { Modbus(Device::address, idle.port(), timeout); });
			});
			registerTest("PortZero", "Reject port zero before attempting a connection", mandatory, [this]() {
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { TCP(Device::address, 0, timeout); });
			});
			registerTest("OversizedPort", "Do not wrap the port into an unrelated endpoint", mandatory, [this]() {
				Device device;
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { TCP(Device::address, 65536u + device.port(), timeout); });
			});
			registerTest("SendDisconnected", "Reject a send on a closed handle", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { sendBytes(tcp, {1}); });
			});
			registerTest("WaitDisconnected", "Reject a poll on a closed handle", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { tcp.WaitForData(0); });
			});
			registerTest("FixedDisconnected", "Reject a fixed read on a closed handle", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { own(tcp.ReceiveFixedPacket(1, 0)); });
			});
			registerTest("VariableDisconnected", "Reject a variable read on a closed handle", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				tcp.Disconnect();
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { own(tcp.ReceiveData(1, 0)); });
			});
			registerTest("PreserveEndpoint", "Remember the configured endpoint after disconnect", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				bus.Disconnect();
				assertTrue(bus.GetIPAddress() == Device::address && bus.GetPort() == device.port() && bus.GetTimeout() == timeout);
			});
		}
	};

	class CTCPIPTransmissionTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "TCPIPTransmission"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("BinarySend", "Preserve zero and high bytes on the wire", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				sendBytes(tcp, {0, 255, 0, 128});
				assertTrue(device.receiveBytes(4) == Bytes{0, 255, 0, 128});
			});
			registerTest("ConsecutiveSends", "Preserve ordering across independent send calls", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				sendBytes(tcp, {1, 2});
				sendBytes(tcp, {3, 4});
				assertTrue(device.receiveBytes(4) == Bytes{1, 2, 3, 4});
			});
			registerTest("LargeSend", "Transfer a payload larger than typical socket buffers", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				const auto bytes = payload(2 * 1024 * 1024 + 17);
				Bytes actual;
				device.run([&]() { actual = device.receiveBytes(bytes.size()); }, [&]() { sendBytes(tcp, bytes); });
				assertTrue(actual == bytes);
			});
			registerTest("LargeReceive", "Accumulate a large fixed length payload in order", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				const auto bytes = payload(1024 * 1024 + 31);
				Bytes actual;
				device.run([&]() { device.sendBytes(bytes); }, [&]() { actual = receive(tcp, uint32_t(bytes.size())); });
				assertTrue(actual == bytes);
			});
			registerTest("FragmentedFixed", "Reassemble fragments split inside a binary packet", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				const Bytes bytes{4, 0, 0, 255, 8, 6};
				device.run([&]() { device.sendFragments(bytes, 2); }, [&]() { assertTrue(receive(tcp, 6) == bytes); });
			});
			registerTest("FixedBoundaries", "Consume only the requested bytes from adjacent packets", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({1, 2, 3, 4, 5});
				assertTrue(receive(tcp, 2) == Bytes{1, 2});
				assertTrue(receive(tcp, 3) == Bytes{3, 4, 5});
			});
			registerTest("VariableRead", "Return available data without waiting to fill the requested capacity", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({42});
				auto packet = own(tcp.ReceiveData(1024, timeout));
				assertTrue(packetData(packet.get()) == Bytes{42});
			});
			registerTest("VariableLimit", "Leave bytes beyond the maximum for a later read", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({9, 8, 7});
				assertTrue(packetData(own(tcp.ReceiveData(1, timeout)).get()) == Bytes{9});
				assertTrue(receive(tcp, 2) == Bytes{8, 7});
			});
			registerTest("Readiness", "Report readiness until all queued bytes have been consumed", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({1, 2});
				assertTrue(tcp.WaitForData(timeout) && receive(tcp, 1) == Bytes{1});
				assertTrue(tcp.WaitForData(timeout) && receive(tcp, 1) == Bytes{2});
				assertTrue(!tcp.WaitForData(0));
			});
			registerTest("IdlePoll", "A negative readiness poll leaves the connection usable", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				assertTrue(!tcp.WaitForData(5) && tcp.IsConnected());
				device.sendBytes({0});
				assertTrue(receive(tcp, 1) == Bytes{0});
			});
			registerTest("ZeroVariable", "A zero length variable read consumes nothing", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({42});
				assertTrue(own(tcp.ReceiveData(0, 0))->IsEmpty() && receive(tcp, 1) == Bytes{42});
			});
			registerTest("ZeroFixed", "Require a positive fixed packet size", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(tcp.ReceiveFixedPacket(0, 0)); });
			});
			registerTest("EmptySend", "Reject a zero byte send", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				uint8_t value = 42;
				expectSDKError(LIBMCENV_ERROR_INVALIDSENDBUFFER, [&]() { tcp.SendBuffer(0, &value); });
			});
			registerTest("NullSend", "Reject an absent input buffer", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_INVALIDSENDBUFFER, [&]() { tcp.SendBuffer(1, nullptr); });
			});
			registerTest("OversizedSend", "Enforce the send limit before accessing input", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				uint8_t value = 0;
				expectSDKError(LIBMCENV_ERROR_SENDCOUNTEXCEEDSMAXIMUM, [&]() { tcp.SendBuffer(268435457, &value); });
			});
			registerTest("OversizedReceive", "Enforce both receive limits before allocating", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_RECEIVECOUNTEXCEEDSMAXIMUM, [&]() { own(tcp.ReceiveFixedPacket(268435457, 0)); });
				expectSDKError(LIBMCENV_ERROR_RECEIVECOUNTEXCEEDSMAXIMUM, [&]() { own(tcp.ReceiveData(268435457, 0)); });
			});
			registerTest("PacketProbe", "Report size without an output buffer", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({0, 1, 255});
				auto packet = own(tcp.ReceiveFixedPacket(3, timeout));
				uint64_t needed = 0;
				packet->GetData(0, &needed, nullptr);
				assertTrue(!packet->IsEmpty() && needed == 3 && packet->GetSize() == 3);
			});
			registerTest("PacketShort", "Report required bytes without overwriting a short buffer", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({0, 1, 255});
				auto packet = own(tcp.ReceiveFixedPacket(3, timeout));
				Bytes data(2, 99);
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { packet->GetData(2, &needed, data.data()); });
				assertTrue(needed == 3 && data == Bytes(2, 99));
			});
			registerTest("PacketPadding", "Leave extra buffer capacity intact", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({0, 1, 255});
				auto packet = own(tcp.ReceiveFixedPacket(3, timeout));
				Bytes data(5, 88);
				packet->GetData(data.size(), nullptr, data.data());
				assertTrue(data == Bytes{0, 1, 255, 88, 88});
			});
			registerTest("EmptyPacket", "Reject reads on an empty packet", mandatory, [this]() {
				LibMCEnv::Impl::CTCPIPPacket packet;
				assertTrue(packet.IsEmpty() && packet.GetSize() == 0);
				expectSDKError(LIBMCENV_ERROR_EMPTYTCPIPPACKET, [&]() { packet.GetData(0, nullptr, nullptr); });
			});
			registerTest("PacketOwnership", "Keep received bytes after subsequent activity and disconnect", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({0, 1, 255});
				auto packet = own(tcp.ReceiveFixedPacket(3, timeout));
				device.sendBytes({8});
				assertTrue(receive(tcp, 1) == Bytes{8});
				tcp.Disconnect();
				assertTrue(packetData(packet.get()) == Bytes{0, 1, 255});
			});
		}
	};

	class CModbusDataTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ModbusData"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("BitsMetadata", "Keep the base address separate from the element count", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				assertTrue(status.GetCount() == 3 && status.GetBaseAddress() == 42);
			});
			registerTest("BitsIndices", "Read relative indices from first to last", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				assertTrue(status.GetValue(0) == 1 && status.GetValue(1) == 0 && status.GetValue(2) == 1);
			});
			registerTest("BitsEnd", "Reject the first index past the end", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSIOINDEX, [&]() { status.GetValue(status.GetCount()); });
			});
			registerTest("BitsBeyond", "Reject an index beyond the end", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSIOINDEX, [&]() { status.GetValue(0xffffffffu); });
			});
			registerTest("BitsProbe", "Report the element count without copying", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				uint64_t needed = 0;
				status.GetValues(0, &needed, nullptr);
				assertTrue(needed == 3);
			});
			registerTest("BitsCopy", "Copy all elements and preserve their order", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				Bytes values(3);
				status.GetValues(3, nullptr, values.data());
				assertTrue(values == Bytes{1, 0, 1});
			});
			registerTest("BitsPadding", "Leave unused output elements untouched", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				Bytes values(5, 77);
				status.GetValues(5, nullptr, values.data());
				assertTrue(values == Bytes{1, 0, 1, 77, 77});
			});
			registerTest("BitsShort", "Return the required count before rejecting a short buffer", mandatory, [this]() {
				Bits status(42);
				status.getInternalData() = {true, false, true};
				Bytes values(2, 77);
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { status.GetValues(2, &needed, values.data()); });
				assertTrue(needed == 3 && values == Bytes(2, 77));
			});
			registerTest("BitsEmpty", "Report empty data on a bulk query", mandatory, [this]() {
				Bits status(0);
				assertTrue(status.GetCount() == 0);
				expectSDKError(LIBMCENV_ERROR_MODBUSIOSTATUSEMPTY, [&]() { status.GetValues(0, nullptr, nullptr); });
			});
			registerTest("BitsEmptyIndex", "Reject the first index of an empty data set", mandatory, [this]() {
				Bits status(0);
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSIOINDEX, [&]() { status.GetValue(0); });
			});
			registerTest("RegistersMetadata", "Keep the base address separate from the element count", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				assertTrue(status.GetCount() == 3 && status.GetBaseAddress() == 65533);
			});
			registerTest("RegistersIndices", "Read relative indices from first to last", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				assertTrue(status.GetValue(0) == 0 && status.GetValue(1) == 0x1234 && status.GetValue(2) == 65535);
			});
			registerTest("RegistersEnd", "Reject the first index past the end", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSREGISTERINDEX, [&]() { status.GetValue(status.GetCount()); });
			});
			registerTest("RegistersBeyond", "Reject an index beyond the end", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSREGISTERINDEX, [&]() { status.GetValue(0xffffffffu); });
			});
			registerTest("RegistersProbe", "Report the element count without copying", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				uint64_t needed = 0;
				status.GetValues(0, &needed, nullptr);
				assertTrue(needed == 3);
			});
			registerTest("RegistersCopy", "Copy all elements and preserve their order", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				Words values(3);
				status.GetValues(3, nullptr, values.data());
				assertTrue(values == Words{0, 0x1234, 65535});
			});
			registerTest("RegistersPadding", "Leave unused output elements untouched", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				Words values(5, 77);
				status.GetValues(5, nullptr, values.data());
				assertTrue(values == Words{0, 0x1234, 65535, 77, 77});
			});
			registerTest("RegistersShort", "Return the required count before rejecting a short buffer", mandatory, [this]() {
				Registers status(65533);
				status.getInternalData() = {0, 0x1234, 65535};
				Words values(2, 77);
				uint64_t needed = 0;
				expectSDKError(LIBMCENV_ERROR_BUFFERTOOSMALL, [&]() { status.GetValues(2, &needed, values.data()); });
				assertTrue(needed == 3 && values == Words(2, 77));
			});
			registerTest("RegistersEmpty", "Report empty data on a bulk query", mandatory, [this]() {
				Registers status(0);
				assertTrue(status.GetCount() == 0);
				expectSDKError(LIBMCENV_ERROR_MODBUSIOSTATUSEMPTY, [&]() { status.GetValues(0, nullptr, nullptr); });
			});
			registerTest("RegistersEmptyIndex", "Reject the first index of an empty data set", mandatory, [this]() {
				Registers status(0);
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSREGISTERINDEX, [&]() { status.GetValue(0); });
			});
		}
	};

	class CModbusProtocolTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "ModbusProtocol"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("CoilBitOrder", "Interpret coil data least significant bit first", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({1, 0x12, 0x34, 0, 10}, {1, 2, 0x81, 0xfd}, [&]() {
					auto bits = own(bus.ReadCoilStatus(0x1234, 10));
					Bytes values(10);
					bits->GetValues(10, nullptr, values.data());
					assertTrue(bits->GetBaseAddress() == 0x1234 && bits->GetCount() == 10);
					assertTrue(values == Bytes{1, 0, 0, 0, 0, 0, 0, 1, 1, 0});
				});
			});
			registerTest("DiscreteInputs", "Preserve input address and discard unused high bits", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({2, 0, 7, 0, 9}, {2, 2, 0x42, 0xfe}, [&]() {
					auto bits = own(bus.ReadInputStatus(7, 9));
					assertTrue(bits->GetBaseAddress() == 7 && bits->GetCount() == 9);
					assertTrue(bits->GetValue(1) && bits->GetValue(6) && !bits->GetValue(8));
				});
			});
			registerTest("HoldingOrder", "Decode full width big endian holding registers", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({3, 0xab, 0xcd, 0, 3}, {3, 6, 0, 0, 0x80, 1, 255, 255}, [&]() {
					auto data = own(bus.ReadHoldingRegisters(0xabcd, 3));
					Words values(3);
					data->GetValues(3, nullptr, values.data());
					assertTrue(data->GetBaseAddress() == 0xabcd && values == Words{0, 0x8001, 65535});
				});
			});
			registerTest("InputOrder", "Read the final two register addresses without wrapping", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({4, 255, 254, 0, 2}, {4, 4, 0, 42, 18, 52}, [&]() {
					auto data = own(bus.ReadInputRegisters(65534, 2));
					assertTrue(data->GetCount() == 2 && data->GetValue(0) == 42 && data->GetValue(1) == 0x1234);
				});
			});
			registerTest("DiagnosticEcho", "Return the nonzero diagnostic echo word", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({8, 0, 0, 0xab, 0xcd}, {8, 0, 0, 0xab, 0xcd}, [&]() {
					assertTrue(bus.DiagnosisCall(0, 0xabcd) == 0xabcd);
				});
			});
			registerTest("DiagnosticCounter", "Return the diagnostic counter received from the device", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({8, 0, 11, 0, 0}, {8, 0, 11, 0x43, 0x21}, [&]() {
					assertTrue(bus.DiagnosisCall(11, 0) == 0x4321);
				});
			});
			registerTest("WriteCoils", "Normalize nonzero states and pack a partial final byte", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes values{1, 0, 0, 0, 0, 0, 0, 7, 0, 255};
				device.transact({15, 0x12, 0x34, 0, 10, 2, 0x81, 2}, {15, 0x12, 0x34, 0, 10}, [&]() {
					bus.ForceMultipleCoils(0x1234, values.size(), values.data());
				});
			});
			registerTest("WriteRegisters", "Transmit register words in network order", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Words values{0, 0x1234, 65535};
				device.transact({16, 0, 9, 0, 3, 6, 0, 0, 18, 52, 255, 255}, {16, 0, 9, 0, 3}, [&]() {
					bus.PresetMultipleRegisters(9, values.size(), values.data());
				});
			});
			registerTest("MaxReadBits", "Read 2000 discrete inputs spanning 250 bytes", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes reply{2, 250};
				reply.resize(252, 255);
				device.transact({2, 0, 0, 7, 208}, reply, [&]() {
					auto bits = own(bus.ReadInputStatus(0, 2000));
					assertTrue(bits->GetCount() == 2000 && bits->GetValue(1999));
				});
			});
			registerTest("MaxReadWords", "Read 125 registers in a single transaction", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes reply{3, 250};
				reply.resize(252, 0x55);
				device.transact({3, 0, 0, 0, 125}, reply, [&]() {
					auto words = own(bus.ReadHoldingRegisters(0, 125));
					assertTrue(words->GetCount() == 125 && words->GetValue(124) == 0x5555);
				});
			});
			registerTest("MaxWriteCoils", "Write a full SDK coil block", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes values(1024, 1);
				Bytes request{15, 0, 0, 4, 0, 128};
				request.resize(134, 255);
				device.transact(request, {15, 0, 0, 4, 0}, [&]() { bus.ForceMultipleCoils(0, 1024, values.data()); });
			});
			registerTest("MaxWriteWords", "Write 123 registers with a valid one byte data length", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Words values(123, 65535);
				Bytes request{16, 0, 0, 0, 123, 246};
				request.resize(252, 255);
				device.transact(request, {16, 0, 0, 0, 123}, [&]() { bus.PresetMultipleRegisters(0, 123, values.data()); });
			});
			registerTest("TransactionIDs", "Use distinct transaction IDs for consecutive reads", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint16_t ids[2]{};
				device.run([&]() {
					for (auto& id : ids) {
						id = device.expectRequest(readOne);
						device.sendBytes(Device::response(id, oneReply));
					}
				}, [&]() {
					assertTrue(readValue(bus) == 0x1234 && readValue(bus) == 0x1234);
				});
				assertTrue(ids[0] != ids[1]);
			});
			registerTest("EmptyCoils", "Require input data for coil writes", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint8_t v = 1;
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPCOILCOUNT, [&]() { bus.ForceMultipleCoils(0, 0, &v); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPCOILCOUNT, [&]() { bus.ForceMultipleCoils(0, 1, nullptr); });
			});
			registerTest("EmptyWords", "Require input data for register writes", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint16_t v = 1;
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { bus.PresetMultipleRegisters(0, 0, &v); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { bus.PresetMultipleRegisters(0, 1, nullptr); });
			});
			registerTest("TooManyCoils", "Reject writes larger than the SDK coil limit", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes values(1025, 1);
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPCOILCOUNT, [&]() { bus.ForceMultipleCoils(0, values.size(), values.data()); });
			});
			registerTest("TooManyWords", "Reject writes beyond the register payload limit", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Words values(124, 1);
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { bus.PresetMultipleRegisters(0, values.size(), values.data()); });
			});
			registerTest("CoilAddress", "Reject a coil write crossing the address limit", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Bytes values{1, 0};
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { bus.ForceMultipleCoils(65535, 2, values.data()); });
			});
			registerTest("RegisterAddress", "Reject a register write with a truncated start address", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				Words values{1};
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { bus.PresetMultipleRegisters(65536, 1, values.data()); });
			});
			registerTest("ReadAddress", "Reject oversized and wrapping read addresses", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(bus.ReadCoilStatus(65536, 1)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(bus.ReadInputStatus(65535, 2)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(bus.ReadHoldingRegisters(0xffffffffu, 2)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDPARAM, [&]() { own(bus.ReadInputRegisters(65535, 2)); });
			});
			registerTest("CoilStatusCount", "Reject zero and excessive CoilStatus quantities before sending", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDCOILSTATUSBITCOUNT, [&]() { own(bus.ReadCoilStatus(0, 0)); });
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDCOILSTATUSBITCOUNT, [&]() { own(bus.ReadCoilStatus(0, 2001)); });
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDCOILSTATUSBITCOUNT, [&]() { own(bus.ReadCoilStatus(0, 65537)); });
			});
			registerTest("CoilStatusFunction", "Reject a mismatched reply function for CoilStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({1, 0, 0, 0, 9}, {2, 2, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDCOILSTATUSRESPONSE, [&]() { own(bus.ReadCoilStatus(0, 9)); });
				});
			});
			registerTest("CoilStatusEmpty", "Reject a empty response for CoilStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({1, 0, 0, 0, 9}, {1, 0}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPCOILSTATUSRESPONSEEMPTY, [&]() { own(bus.ReadCoilStatus(0, 9)); });
				});
			});
			registerTest("CoilStatusSize", "Reject a self-consistent but incomplete sample count for CoilStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({1, 0, 0, 0, 9}, {1, 1, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDCOILSTATUSRESPONSESIZE, [&]() { own(bus.ReadCoilStatus(0, 9)); });
				});
			});
			registerTest("InputStatusCount", "Reject zero and excessive InputStatus quantities before sending", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTSTATUSBITCOUNT, [&]() { own(bus.ReadInputStatus(0, 0)); });
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTSTATUSBITCOUNT, [&]() { own(bus.ReadInputStatus(0, 2001)); });
				expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTSTATUSBITCOUNT, [&]() { own(bus.ReadInputStatus(0, 65537)); });
			});
			registerTest("InputStatusFunction", "Reject a mismatched reply function for InputStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({2, 0, 0, 0, 9}, {3, 2, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTSTATUSRESPONSE, [&]() { own(bus.ReadInputStatus(0, 9)); });
				});
			});
			registerTest("InputStatusEmpty", "Reject a empty response for InputStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({2, 0, 0, 0, 9}, {2, 0}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINPUTSTATUSRESPONSEEMPTY, [&]() { own(bus.ReadInputStatus(0, 9)); });
				});
			});
			registerTest("InputStatusSize", "Reject a self-consistent but incomplete sample count for InputStatus", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({2, 0, 0, 0, 9}, {2, 1, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTSTATUSRESPONSESIZE, [&]() { own(bus.ReadInputStatus(0, 9)); });
				});
			});
			registerTest("HoldingRegistersCount", "Reject zero and excessive HoldingRegisters quantities before sending", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadHoldingRegisters(0, 0)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadHoldingRegisters(0, 126)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadHoldingRegisters(0, 65537)); });
			});
			registerTest("HoldingRegistersFunction", "Reject a mismatched reply function for HoldingRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({3, 0, 0, 0, 2}, {4, 2, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDHOLDINGREGISTERSRESPONSE, [&]() { own(bus.ReadHoldingRegisters(0, 2)); });
				});
			});
			registerTest("HoldingRegistersEmpty", "Reject a empty response for HoldingRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({3, 0, 0, 0, 2}, {3, 0}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPHOLDINGREGISTERSRESPONSEEMPTY, [&]() { own(bus.ReadHoldingRegisters(0, 2)); });
				});
			});
			registerTest("HoldingRegistersSize", "Reject a self-consistent but incomplete sample count for HoldingRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({3, 0, 0, 0, 2}, {3, 1, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDHOLDINGREGISTERSRESPONSESIZE, [&]() { own(bus.ReadHoldingRegisters(0, 2)); });
				});
			});
			registerTest("InputRegistersCount", "Reject zero and excessive InputRegisters quantities before sending", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadInputRegisters(0, 0)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadInputRegisters(0, 126)); });
				expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREGISTERCOUNT, [&]() { own(bus.ReadInputRegisters(0, 65537)); });
			});
			registerTest("InputRegistersFunction", "Reject a mismatched reply function for InputRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({4, 0, 0, 0, 2}, {5, 2, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTREGISTERSRESPONSE, [&]() { own(bus.ReadInputRegisters(0, 2)); });
				});
			});
			registerTest("InputRegistersEmpty", "Reject a empty response for InputRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({4, 0, 0, 0, 2}, {4, 0}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINPUTREGISTERSRESPONSEEMPTY, [&]() { own(bus.ReadInputRegisters(0, 2)); });
				});
			});
			registerTest("InputRegistersSize", "Reject a self-consistent but incomplete sample count for InputRegisters", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({4, 0, 0, 0, 2}, {4, 1, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPINVALIDINPUTREGISTERSRESPONSESIZE, [&]() { own(bus.ReadInputRegisters(0, 2)); });
				});
			});
		}
	};

	class CCommunicationRecoveryTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "CommunicationRecovery"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("IdleFixed", "Return an empty fixed packet on timeout and keep the session open", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([]() {}, [&]() {
					auto packet = own(tcp.ReceiveFixedPacket(3, 25));
					assertTrue(packet->IsEmpty() && packet->GetSize() == 0 && tcp.IsConnected());
				});
				device.sendBytes({1, 2, 3});
				assertTrue(receive(tcp, 3) == Bytes{1, 2, 3});
			});
			registerTest("IdleVariable", "Return an empty packet when no bytes are available", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([]() {}, [&]() { assertTrue(own(tcp.ReceiveData(128, 25))->IsEmpty()); });
				assertTrue(tcp.IsConnected());
			});
			registerTest("NonblockingRead", "Poll for data without waiting when the timeout is zero", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([]() {}, [&]() { assertTrue(own(tcp.ReceiveData(1, 0))->IsEmpty()); });
				device.sendBytes({55});
				assertTrue(tcp.WaitForData(timeout));
				assertTrue(packetData(own(tcp.ReceiveData(1, 0)).get()) == Bytes{55});
			});
			registerTest("RetryFixed", "Keep the partial prefix for a later fixed packet retry", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({10, 11});
				assertTrue(tcp.WaitForData(timeout));
				device.run([]() {}, [&]() { assertTrue(own(tcp.ReceiveFixedPacket(4, 25))->IsEmpty()); });
				assertTrue(tcp.WaitForData(0));
				device.sendBytes({12, 13});
				assertTrue(receive(tcp, 4) == Bytes{10, 11, 12, 13});
			});
			registerTest("RetryVariable", "Let variable reads consume a timed out fixed packet prefix", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({4, 5});
				assertTrue(tcp.WaitForData(timeout));
				device.run([]() {}, [&]() { assertTrue(own(tcp.ReceiveFixedPacket(3, 25))->IsEmpty()); });
				assertTrue(packetData(own(tcp.ReceiveData(1, 0)).get()) == Bytes{4});
				assertTrue(receive(tcp, 1) == Bytes{5});
			});
			registerTest("DiscardPrefix", "Clear incomplete bytes when reconnecting to a new session", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({7});
				assertTrue(tcp.WaitForData(timeout));
				device.run([]() {}, [&]() { assertTrue(own(tcp.ReceiveFixedPacket(2, 20))->IsEmpty()); });
				tcp.Reconnect();
				device.acceptClient();
				device.sendBytes({8, 9});
				assertTrue(receive(tcp, 2) == Bytes{8, 9});
			});
			registerTest("CloseOnPoll", "Distinguish a peer shutdown from available bytes", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.closeClient();
				assertTrue(!tcp.WaitForData(timeout) && !tcp.IsConnected());
			});
			registerTest("CloseOnRead", "Report orderly peer shutdown and allow reconnect", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.closeClient();
				expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { own(tcp.ReceiveData(8, timeout)); });
				assertTrue(!tcp.IsConnected());
				tcp.Reconnect();
				device.acceptClient();
				device.sendBytes({42});
				assertTrue(receive(tcp, 1) == Bytes{42});
			});
			registerTest("CloseMidPacket", "Never report a truncated fixed packet as successful", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({0, 5});
				device.closeClient();
				expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { own(tcp.ReceiveFixedPacket(4, timeout)); });
				assertTrue(!tcp.IsConnected());
			});
			registerTest("DrainBeforeClose", "Deliver queued data before observing the remote close", mandatory, [this]() {
				Device device;
				TCP tcp(Device::address, device.port(), timeout);
				device.acceptClient();
				device.sendBytes({1, 2, 3});
				device.closeClient();
				assertTrue(tcp.WaitForData(timeout) && receive(tcp, 3) == Bytes{1, 2, 3});
				expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { own(tcp.ReceiveData(1, timeout)); });
			});
			registerTest("DisconnectedModbus", "Reject requests after explicit disconnect without dereferencing a released socket", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				bus.Disconnect();
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { readValue(bus); });
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { bus.DiagnosisCall(0, 1); });
			});
			registerTest("SplitHeader", "Reassemble a Modbus header arriving in two fragments", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					device.sendFragments(Device::response(device.expectRequest(readOne), oneReply), 3);
				}, [&]() { assertTrue(readValue(bus) == 0x1234); });
			});
			registerTest("SplitPayload", "Reassemble a register split across separate TCP sends", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					device.sendFragments(Device::response(device.expectRequest(readOne), oneReply), 10);
				}, [&]() { assertTrue(readValue(bus) == 0x1234); });
			});
			registerTest("SilentDevice", "End a timed out transaction and reject further reads until reconnect", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), 150);
				device.acceptClient();
				device.run([&]() { device.expectRequest(readOne); }, [&]() {
					expectSDKError(LIBMCENV_ERROR_INSUFFICIENTMODBUSTCPRESPONSEHEADER, [&]() { readValue(bus); });
				});
				assertTrue(!bus.IsConnected());
				expectSDKError(LIBMCENV_ERROR_SOCKETNOTCONNECTED, [&]() { readValue(bus); });
			});
			registerTest("PartialResponse", "Disconnect when the declared payload does not arrive", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), 300);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes.pop_back();
					device.sendBytes(bytes);
				}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPRESPONSELENGTHMISMATCH, [&]() { readValue(bus); });
				});
				assertTrue(!bus.IsConnected());
			});
			registerTest("RestartDevice", "Recover after a device closes midway through a Modbus response", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes.resize(9);
					device.sendBytes(bytes);
					device.closeClient();
				}, [&]() { expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
				bus.Reconnect();
				device.acceptClient();
				device.transact(readOne, oneReply, [&]() { assertTrue(readValue(bus) == 0x1234); });
			});
			registerTest("DeviceException", "Reject an exception response and consume it before the next request", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact(readOne, {0x83, 2}, [&]() {
					expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { readValue(bus); });
				});
				assertTrue(bus.IsConnected());
				device.transact(readOne, oneReply, [&]() { assertTrue(readValue(bus) == 0x1234); });
			});
			registerTest("InvalidException", "Reject a malformed exception payload", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact(readOne, {0x83, 2, 3}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPRESPONSELENGTHMISMATCH, [&]() { readValue(bus); });
				});
			});
			registerTest("WriteException", "Never accept a device exception as a successful write", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint16_t value = 5;
				device.transact({16, 0, 1, 0, 1, 2, 0, 5}, {0x90, 3}, [&]() {
					expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { bus.PresetMultipleRegisters(1, 1, &value); });
				});
			});
			registerTest("CoilAcknowledgement", "Verify the acknowledged coil address", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint8_t value = 1;
				device.transact({15, 0, 1, 0, 1, 1, 1}, {15, 0, 2, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { bus.ForceMultipleCoils(1, 1, &value); });
				});
			});
			registerTest("RegisterAcknowledgement", "Verify the acknowledged register count", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint16_t value = 1;
				device.transact({16, 0, 1, 0, 1, 2, 0, 1}, {16, 0, 1, 0, 2}, [&]() {
					expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { bus.PresetMultipleRegisters(1, 1, &value); });
				});
			});
			registerTest("ShortAcknowledgement", "Reject incomplete write confirmations", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				uint8_t value = 1;
				device.transact({15, 0, 1, 0, 1, 1, 1}, {15, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_MODBUSTCPRESPONSELENGTHMISMATCH, [&]() { bus.ForceMultipleCoils(1, 1, &value); });
				});
			});
			registerTest("DiagnosticMismatch", "Check the returned diagnostic subfunction", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.transact({8, 0, 11, 0, 0}, {8, 0, 13, 0, 1}, [&]() {
					expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { bus.DiagnosisCall(11, 0); });
				});
			});
			registerTest("Transaction", "Reject an invalid transaction identifier and close the mismatched session", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes[0] ^= 1;
					device.sendBytes(bytes);
				}, [&]() { expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPTRANSACTIONIDRESPONSE, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
			});
			registerTest("Protocol", "Reject an invalid protocol identifier and close the mismatched session", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes[3] = 1;
					device.sendBytes(bytes);
				}, [&]() { expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPPROTOCOLIDRESPONSE, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
			});
			registerTest("Unit", "Reject an invalid unit identifier and close the mismatched session", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes[6] = 42;
					device.sendBytes(bytes);
				}, [&]() { expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPUNITIDENTIFIERRESPONSE, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
			});
			registerTest("ShortLength", "Reject an invalid frame length and close the mismatched session", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes[5] = 1;
					device.sendBytes(bytes);
				}, [&]() { expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPREQUEST, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
			});
			registerTest("ExcessLength", "Reject an invalid payload length and close the mismatched session", mandatory, [this]() {
				Device device;
				Modbus bus(Device::address, device.port(), timeout);
				device.acceptClient();
				device.run([&]() {
					auto bytes = Device::response(device.expectRequest(readOne), oneReply);
					bytes[4] = 1;
					device.sendBytes(bytes);
				}, [&]() { expectSDKError(LIBMCENV_ERROR_INVALIDMODBUSTCPPAYLOADSIZE, [&]() { readValue(bus); }); });
				assertTrue(!bus.IsConnected());
			});
		}
	};

	class CDriverCommunicationTests : public CEnvironmentChecks {
	public:
		std::string getTestGroupName() override { return "DriverCommunication"; }

		void registerTests() override
		{
			const auto mandatory = eUnitTestCategory::utMandatoryPass;
			registerTest("TCPFactory", "Open a real loopback session through the driver SDK", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				assertTrue(tcp->IsConnected() && tcp->GetIPAddress() == Device::address);
				assertTrue(tcp->GetPort() == device.port() && tcp->GetTimeout() == timeout);
			});
			registerTest("ModbusFactory", "Open a Modbus session through the driver SDK", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				assertTrue(bus->IsConnected() && bus->GetIPAddress() == Device::address);
				assertTrue(bus->GetPort() == device.port() && bus->GetTimeout() == timeout);
			});
			registerTest("TCPRoundTrip", "Exchange a binary request and a fragmented response through the driver", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				Bytes request{10, 0, 3, 255};
				sendBytes(*tcp, request);
				assertTrue(device.receiveBytes(4) == request);
				device.run([&]() { device.sendFragments({4, 5, 6}, 1); }, [&]() {
					assertTrue(receive(*tcp, 3) == Bytes{4, 5, 6});
				});
			});
			registerTest("RegisterReadback", "Read the actual register bytes just written by the driver", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				device.run([&]() {
					auto write = device.receiveRequest();
					if (write.pdu != Bytes{16, 0, 7, 0, 1, 2, 0xca, 0xfe})
						throw std::runtime_error("Unexpected register write");
					device.sendBytes(Device::response(write.transaction, {16, 0, 7, 0, 1}));
					device.sendBytes(Device::response(device.expectRequest(readOne), {3, 2, write.pdu[6], write.pdu[7]}));
				}, [&]() {
					uint16_t value = 0xcafe;
					bus->PresetMultipleRegisters(7, 1, &value);
					assertTrue(readValue(*bus) == value);
				});
			});
			registerTest("DigitalIO", "Write a coil pattern and read the corresponding digital inputs", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				Bytes outputs{1, 0, 1, 1};
				device.transact({15, 0, 3, 0, 4, 1, 13}, {15, 0, 3, 0, 4}, [&]() {
					bus->ForceMultipleCoils(3, outputs.size(), outputs.data());
				});
				device.transact({2, 0, 3, 0, 4}, {2, 1, 13}, [&]() {
					auto inputs = own(bus->ReadInputStatus(3, 4));
					Bytes values(4);
					inputs->GetValues(4, nullptr, values.data());
					assertTrue(values == outputs);
				});
			});
			registerTest("IndependentSessions", "Closing a TCP handle leaves the driver Modbus connection operational", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				Device other;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, other.port(), timeout));
				other.acceptClient();
				tcp->Disconnect();
				assertTrue(device.clientClosed() && bus->IsConnected());
				other.transact(readOne, oneReply, [&]() { assertTrue(readValue(*bus) == 0x1234); });
			});
			registerTest("TCPAfterRelease", "Retain a usable TCP handle after releasing the driver environment", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				driver.reset();
				device.sendBytes({33});
				assertTrue(receive(*tcp, 1) == Bytes{33});
				tcp.reset();
				assertTrue(device.clientClosed());
			});
			registerTest("ModbusAfterRelease", "Keep an owned Modbus session alive when the driver environment is released", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				driver.reset();
				device.transact(readOne, oneReply, [&]() { assertTrue(readValue(*bus) == 0x1234); });
				bus.reset();
				assertTrue(device.clientClosed());
			});
			registerTest("TCPRestart", "Reconnect after the driver observes remote closure", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				device.closeClient();
				expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { own(tcp->ReceiveFixedPacket(1, timeout)); });
				tcp->Reconnect();
				device.acceptClient();
				sendBytes(*tcp, {42});
				assertTrue(device.receiveBytes(1) == Bytes{42});
			});
			registerTest("ModbusRestart", "Use the same driver connection after a simulated controller restart", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				device.run([&]() {
					device.expectRequest(readOne);
					device.closeClient();
				}, [&]() { expectSDKError(LIBMCENV_ERROR_CONNECTIONCLOSED, [&]() { readValue(*bus); }); });
				bus->Reconnect();
				device.acceptClient();
				device.transact(readOne, oneReply, [&]() { assertTrue(readValue(*bus) == 0x1234); });
			});
			registerTest("FactoryRecovery", "Recover from a refused endpoint using the same driver environment", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				Device offline(false);
				expectSDKError(LIBMCENV_ERROR_COULDNOTCONNECT, [&]() { own(driver->CreateTCPIPConnection(Device::address, offline.port(), timeout)); });
				auto tcp = own(driver->CreateTCPIPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				assertTrue(tcp->IsConnected());
			});
			registerTest("StatusLifetime", "Preserve a register snapshot after releasing the driver and connection", mandatory, [this]() {
				CEnvironmentFixture f;
				auto driver = makeDriver(f);
				Device device;
				auto bus = own(driver->CreateModbusTCPConnection(Device::address, device.port(), timeout));
				device.acceptClient();
				std::unique_ptr<LibMCEnv::Impl::IModbusTCPRegisterStatus> data;
				device.transact(readOne, oneReply, [&]() { data = own(bus->ReadHoldingRegisters(7, 1)); });
				driver.reset();
				bus.reset();
				assertTrue(device.clientClosed() && data->GetBaseAddress() == 7 && data->GetValue(0) == 0x1234);
			});
		}
	};
}

void AMCUnitTest::CUnitTests::registerCommunicationTests()
{
	registerTestGroup(std::make_shared<CTCPIPConnectionTests>());
	registerTestGroup(std::make_shared<CTCPIPTransmissionTests>());
	registerTestGroup(std::make_shared<CModbusDataTests>());
	registerTestGroup(std::make_shared<CModbusProtocolTests>());
	registerTestGroup(std::make_shared<CCommunicationRecoveryTests>());
	registerTestGroup(std::make_shared<CDriverCommunicationTests>());
}
