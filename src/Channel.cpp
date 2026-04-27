/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Channel.cpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/20 11:09:40 by lhusarov          #+#    #+#             */
/*   Updated: 2026/04/27 15:16:38 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/Server.hpp"
#include "../include/Logger.hpp"

/**
 * @brief Handle the IRC JOIN command for a client.
 * This function processes a JOIN request and adds the client to the
 * specified channel if the command is valid.
 * @note If the channel does not exist yet, it is created automatically.
 * @note The first client joining a channel is assigned operator status.
 * @note The function silently ignores invalid JOIN commands.
 */
void Server::handleJoin(Client &cl, const std::string &line)
{
	if (!cl.registered)
		return;

	if (line.size() <= 5)
		return;

	std::istringstream iss(line.substr(5));
	std::string	channelName;
	std::string providedKey;
	iss >> channelName >> providedKey;

	if (channelName.empty())
		return;

	if (channelName[0] != '#')
		return;

	Channel &ch = _state.getOrCreateChannel(channelName);

    if (ch.user_limit >= 0 && (int)ch.members.size() >= ch.user_limit)
    {
        enqueueToClient(cl.fd, ":ircserv 471 " + cl.nick + " " + ch.name +
            " :Cannot join channel (+l)\r\n");
        return;
    }

    if (ch.invite_only && ch.invited.find(cl.nick) == ch.invited.end())
    {
        enqueueToClient(cl.fd, ":ircserv 473 " + cl.nick + " " + ch.name +
            " :Cannot join channel (+i)\r\n");
        return;
    }

    if (ch.has_key)
    {
        if (providedKey.empty() || providedKey != ch.key)
        {
            enqueueToClient(cl.fd, ":ircserv 475 " + cl.nick + " " + ch.name +
                " :Cannot join channel (+k)\r\n");
            return;
        }
    }

	bool firstMember = ch.members.empty();

	if (!_state.addMember(ch, cl.fd))
		return;

	if (ch.invite_only)
		ch.invited.erase(cl.nick);

	if (firstMember)
		_state.setOperator(ch, cl.fd, true);

	std::string joinMsg = ":" + cl.nick + "!" + cl.user + "@localhost JOIN " + ch.name + "\r\n";

	broadcastToChannel(ch, joinMsg);
	sendNamesReply(cl, ch);
}

/**
 * @brief Send the IRC NAMES reply for a channel to a specific client.
 * @note Operator nicknames are prefixed with '@'.
 * @note The message format follows the IRC specification for
 *       RPL_NAMREPLY (353) and RPL_ENDOFNAMES (366).
 */
void Server::sendNamesReply(Client &cl, Channel &ch)
{
	std::string names;
	LOG("[NAMES] channel=" << ch.name
              << " members.size=" << ch.members.size()
              << "\n");
	for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
		 it != ch.members.end(); ++it)
	{
		Client *member = _state.getClient(it->first);
		if (!member)
			continue;
		LOG("[NAMES] fd=" << it->first
                  << " client_exists=" << (member != NULL) << std::endl;);
		if (member)
            LOG(" nick=" << member->nick << std::endl);
		if (!names.empty())
			names += " ";
		if (it->second.is_operator)
			names += "@";
		names += member->nick;
	}
	enqueueToClient(cl.fd, ":ircserv 353 " + cl.nick + " = " + ch.name + " :" + names + "\r\n");
	enqueueToClient(cl.fd, ":ircserv 366 " + cl.nick + " " + ch.name + " :End of /NAMES list.\r\n");
}

/**
 * @brief Send a message to every member of a channel.
 */
void Server::broadcastToChannel(Channel &ch, const std::string &msg)
{
	for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
		 it != ch.members.end(); ++it)
	{
		enqueueToClient(it->first, msg);
	}
}
