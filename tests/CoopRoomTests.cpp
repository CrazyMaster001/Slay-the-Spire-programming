// c++ -std=c++14 -IClasses tests/CoopRoomTests.cpp Classes/CoopNet.cpp Classes/Relic.cpp -o /tmp/coop_rooms
#include "CoopSession.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

using namespace coop;

int main() {
    assert(validRoomCode("123456") && !validRoomCode("12345") && !validRoomCode("12.456"));
    assert(validIPv4("127.0.0.1") && validIPv4("100.79.1.2") && !validIPv4("192.168.0.256"));
    assert(!validIPv4("123456") && !validIPv4("1.2.3") && !validIPv4("0.0.0.0"));
    for (const auto& address : localAddresses()) {
        assert(validIPv4(address) && address.find("127.") != 0);
        std::cout << "LAN IPv4: " << address << std::endl;
    }

    constexpr std::uint16_t port = 19527;
    CoopSession host, guest;
    auto pump = [&](int millis) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(millis);
        do {
            host.update();
            guest.update();
            if (guest.hasRemoteState() && guest.sessionState() == SessionState::Ready) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        } while (std::chrono::steady_clock::now() < until);
    };
    assert(host.host(port));
    const auto code = host.roomCode();
    assert(validRoomCode(code));
    assert(!guest.joinRoom("abc", port));
    assert(guest.joinRoom("000000", port));
    pump(60);
    assert(host.sessionState() == SessionState::Listening);
    assert(guest.sessionState() == SessionState::Searching);
    guest.reset();

    assert(guest.joinRoom(code, port));
    pump(1500);
    assert(host.sessionState() == SessionState::Ready);
    assert(guest.hasRemoteState() && guest.view().phase == CoopState::Lobby);
    guest.close();
    pump(80);
    assert(host.sessionState() == SessionState::Closed);

    assert(host.host(port));
    assert(guest.join("127.0.0.1", port));
    pump(1500);
    assert(guest.hasRemoteState() && host.sessionState() == SessionState::Ready);
    host.close();
    guest.reset();

    // UDP 端口被其他程序占用时，仍可用 TCP 直连。
    RoomDiscovery occupied;
    assert(occupied.open(port, true));
    assert(host.host(port) && host.roomCode().empty());
    assert(guest.join("127.0.0.1", port));
    pump(1500);
    assert(guest.hasRemoteState());
    std::cout << "Co-op room tests passed" << std::endl;
}
