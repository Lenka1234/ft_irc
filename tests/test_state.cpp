#include <iostream>
#include <cstdlib>
#include "ServerState.hpp"

static void expect(bool ok, const std::string& msg)
{
    if (!ok) {
        std::cerr << "FAIL: " << msg << std::endl;
        std::exit(1);
    }
    std::cout << "OK: " << msg << std::endl;
}

int main()
{
    ServerState state;

    // two new clients
    state.clients[10] = Client(10);
    state.clients[11] = Client(11);

    expect(state.hasClient(10), "hasClient finds existing fd");
    expect(!state.hasClient(99), "hasClient false for missing fd");

    Client* c = state.getClient(11);
    expect(c != NULL && c->fd == 11, "getClient returns pointer to correct client");
    expect(state.getClient(99) == NULL, "getClient returns NULL for missing fd");

    // Channel creation
    Channel& a = state.getOrCreateChannel("#a");
    Channel& a2 = state.getOrCreateChannel("#a");
    expect(a.name == "#a", "channel name set");
    expect(&a == &a2, "getOrCreateChannel returns same channel object");

    // Membership
    expect(state.addMember(a, 10), "addMember success for valid client");
    expect(!state.addMember(a, 10), "addMember rejects duplicates");
    expect(!state.addMember(a, 99), "addMember rejects unknown client");

    // Operator flag
    expect(!state.setOperator(a, 11, true), "setOperator fails if not a member");
    expect(state.addMember(a, 11), "addMember second client");
    expect(state.setOperator(a, 11, true), "setOperator works for member");
    expect(a.members[11].is_operator == true, "operator flag is true");
    expect(state.setOperator(a, 11, false), "unset operator flag works");
    expect(a.members[11].is_operator == false, "operator flag is false");

    // Remove membership
    expect(state.removeMember(a, 10), "removeMember removes existing member");
    expect(!state.removeMember(a, 10), "removeMember fails if already removed");

    std::cout << "\nAll state tests passed.\n";
    return 0;
}