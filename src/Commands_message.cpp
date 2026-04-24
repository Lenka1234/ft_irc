/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands_message.cpp                               :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 13:37:22 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 11:25:33 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Server.hpp"
#include "IrcParser.hpp"

#include <sstream>

static std::string makePrefix(const Client &cl)
{
    return ":" + cl.nick + "!" + cl.user + "@localhost";
}

static std::string makeNumeric(const Client &cl, int code, const std::string &tail)
{
    std::ostringstream oss;

    oss << ":ircserv ";

    if (code < 10)
        oss << "00";
    else if (code < 100)
        oss << "0";

    oss << code << " ";

    if (!cl.nick.empty())
        oss << cl.nick << " ";
    else
        oss << "* ";

    oss << tail;
    oss << "\r\n";

    return oss.str();
}

static std::string makePrivmsgWire(const Client &from, const std::string &target, const std::string &text)
{
    std::string prefix = ":" + from.nick + "!" + from.user + "@localhost";
    return prefix + " PRIVMSG " + target + " :" + text + "\r\n";
}

static std::string makeNoticeWire(const Client &from, const std::string &target, const std::string &text)
{
    return makePrefix(from) + " NOTICE " + target + " :" + text + "\r\n";
}

void Server::privmsgCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 2)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "PRIVMSG :Not enough parameters"));
        return;
    }

    std::string target = cmd.params[0];
    std::string text   = cmd.params[1];

    std::string wire = makePrivmsgWire(cl, target, text);
    if (!target.empty() && target[0] == '#')
    {
        Channel *ch = _state.getChannel(target);
        if (!ch)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 403, target + " :No such channel"));
            return;
        }
        if (ch->members.find(cl.fd) == ch->members.end())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 404, target + " :Cannot send to channel"));
            return;
        }
        for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
             it != ch->members.end(); ++it)
        {
            int memberFd = it->first;

            if (memberFd == cl.fd)
                continue;

            if (!_state.getClient(memberFd))
                continue;

            enqueueToClient(memberFd, wire);
        }
        if (cl.capEchoMessage)
            enqueueToClient(cl.fd, wire);
        return;
    }

    Client *dst = _state.findClientByNick(target);
    if (!dst)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, target + " :No such nick/channel"));
        return;
    }
    if (cl.capEchoMessage && dst->fd != cl.fd)
        enqueueToClient(cl.fd, wire);
    enqueueToClient(dst->fd, wire);
}

void Server::noticeCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 2)
        return;

    std::string target = cmd.params[0];
    std::string text   = cmd.params[1];

    if (target.empty() || text.empty())
        return;

    std::string wire = makeNoticeWire(cl, target, text);

    if (!target.empty() && target[0] == '#')
    {
        Channel *ch = _state.getChannel(target);
        if (!ch)
            return;

        if (ch->members.find(cl.fd) == ch->members.end())
            return;

        for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
             it != ch->members.end(); ++it)
        {
            int memberFd = it->first;
            if (memberFd == cl.fd)
                continue;

            if (!_state.getClient(memberFd))
                continue;

            enqueueToClient(memberFd, wire);
        }
        if (cl.capEchoMessage)
            enqueueToClient(cl.fd, wire);
        return;
    }

    Client *dst = _state.findClientByNick(target);
    if (!dst)
        return;

    if (cl.capEchoMessage && dst->fd != cl.fd)
        enqueueToClient(cl.fd, wire);
    enqueueToClient(dst->fd, wire);
}
