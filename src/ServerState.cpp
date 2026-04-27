/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   ServerState.cpp                                    :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:45:35 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/27 14:54:26 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/ServerState.hpp"

static void ensureOneOperator(Channel &ch)
{
    if (ch.members.empty())
        return;

    for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
         it != ch.members.end(); ++it)
    {
        if (it->second.is_operator)
            return;
    }
    ch.members.begin()->second.is_operator = true;
}

bool ServerState::hasClient(int fd) const
{
    return clients.find(fd) != clients.end();
}

Client* ServerState::getClient(int fd)
{
    std::map<int, Client>::iterator it = clients.find(fd);
    if (it == clients.end())
        return NULL;
    return &it->second;
}

Client* ServerState::findClientByNick(const std::string& nick)
{
    for (std::map<int, Client>::iterator it = clients.begin(); it != clients.end(); ++it)
    {
        if (it->second.nick == nick)
            return &it->second;
    }
    return NULL;
}

Channel* ServerState::getChannel(const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name);
    if (it == channels.end())
        return NULL;
    return &it->second;
}

void ServerState::removeClientFromAllChannels(int fd)
{
    Client *cl = getClient(fd);
    std::string nick = (cl ? cl->nick : "");

    for (std::map<std::string, Channel>::iterator it = channels.begin();
         it != channels.end(); )
    {
        it->second.members.erase(fd);

        if (!nick.empty())
            it->second.invited.erase(nick);

        ensureOneOperator(it->second);

        if (it->second.members.empty())
        {
            std::map<std::string, Channel>::iterator doomed = it;
            ++it;
            channels.erase(doomed);
        }
        else
        {
            ++it;
        }
    }
}

Channel& ServerState::getOrCreateChannel(const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name);
    if (it == channels.end())
    {
        channels[name] = Channel(name);
        it = channels.find(name);
    }
    return it->second;
}

bool ServerState::addMember(Channel& ch, int fd)
{
    if (!hasClient(fd))
        return false;

    if (ch.members.find(fd) != ch.members.end())
        return false;

    ch.members[fd] = ChannelMember();
    return true;
}

bool ServerState::removeMember(Channel& ch, int fd)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);
    if (it == ch.members.end())
        return false;
    ch.members.erase(it);
    return true;
}

bool ServerState::setOperator(Channel& ch, int fd, bool value)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);
    if (it == ch.members.end())
        return false;
    it->second.is_operator = value;
    return true;
}
