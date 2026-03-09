/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerState.cpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:35 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/09 16:38:30 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/ServerState.hpp"

bool ServerState::hasClient(int fd) const
{
    return clients.find(fd) != clients.end(); // find() != end() means key exists.
}

Client* ServerState::getClient(int fd)
{
    std::map<int, Client>::iterator it = clients.find(fd); // Search for fd.
    if (it == clients.end()) // If not found...
        return NULL;
    return &it->second; // Otherwise return address of Client.
}

Channel& ServerState::getOrCreateChannel(const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name); // Search by name.
    if (it == channels.end())  // If channel doesn't exist...
    {
        channels[name] = Channel(name); // Create it in the map.
        it = channels.find(name);// Re-find it (now it exists).
    }
    return it->second;// Return the Channel object.
}

bool ServerState::addMember(Channel& ch, int fd)
{
    if (!hasClient(fd))// If we don't know this client...
        return false;

    if (ch.members.find(fd) != ch.members.end()) // If already a member...
        return false;// ...fail (no duplicates).

    ch.members[fd] = ChannelMember();// Insert default member info.
    return true;
}

bool ServerState::removeMember(Channel& ch, int fd)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);// Find membership record.
    if (it == ch.members.end())  // If not present...
        return false; // ...fail.
    ch.members.erase(it); // Remove membership.
    return true;
}

bool ServerState::setOperator(Channel& ch, int fd, bool value)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);   // Find member.
    if (it == ch.members.end())// If not in channel...
        return false;
    it->second.is_operator = value;// Set/unset operator flag.
    return true;// Success.
}
