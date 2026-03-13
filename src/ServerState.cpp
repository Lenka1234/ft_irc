/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerState.cpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:35 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/13 16:44:25 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/ServerState.hpp"

bool ServerState::hasClient(int fd) const
{
    return clients.find(fd) != clients.end(); // find() != end() means key exists
}

Client* ServerState::getClient(int fd)
{
    std::map<int, Client>::iterator it = clients.find(fd); // search for fd
    if (it == clients.end())// if not found
        return NULL;
    return &it->second; // otherwise return address of client
}
Client* ServerState::findClientByNick(const std::string& nick)
{
    for (std::map<int, Client>::iterator it = clients.begin(); it != clients.end(); ++it)// scan all clients
    {
        if (it->second.nick == nick)// if nick matches
            return &it->second;//return pointer to that client
    }
    return NULL;// no nick online
}

Channel* ServerState::getChannel(const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name); //find by channel name
    if (it == channels.end())// if missing
        return NULL;
    return &it->second;// otherwise return channel pointer
}

void ServerState::removeClientFromAllChannels(int fd)
{
    for (std::map<std::string, Channel>::iterator it = channels.begin(); it != channels.end(); ) // iterate channels
    {
        it->second.members.erase(fd);// remove fd from membership (no-op if absent)

        if (it->second.members.empty())//if channel now has zero members
        {
            std::map<std::string, Channel>::iterator doomed = it; //save iterator to erase
            ++it;// move forward BEFORE erase (iterator safety)
            channels.erase(doomed);//remove empty channel from server
        }
        else
        {
            ++it;//channel still has users; keep it
        }
    }
}
Channel& ServerState::getOrCreateChannel(const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name);//search by name
    if (it == channels.end())//if channel doesn't exist
    {
        channels[name] = Channel(name);//create it in the map
        it = channels.find(name);//re-find it (now it exists)
    }
    return it->second;//return the channel object
}

bool ServerState::addMember(Channel& ch, int fd)
{
    if (!hasClient(fd))//if we don't know this client
        return false;

    if (ch.members.find(fd) != ch.members.end()) // if already a member
        return false;//(no duplicates)

    ch.members[fd] = ChannelMember();//insert default member info
    return true;
}

bool ServerState::removeMember(Channel& ch, int fd)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);//find membership record
    if (it == ch.members.end())  // if not present
        return false; 
    ch.members.erase(it); //remove membership
    return true;
}

bool ServerState::setOperator(Channel& ch, int fd, bool value)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);//find member
    if (it == ch.members.end())//if not in channel
        return false;
    it->second.is_operator = value;// set/unset operator flag
    return true;
}
