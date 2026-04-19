/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands_message.cpp                               :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 13:37:22 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/19 13:59:50 by afajnoro         ###   ########.fr       */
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
    std::ostringstream oss; //string builder

    oss << ":ircserv ";

    if (code < 10)//pad numeric codes to 3 digits
        oss << "00";
    else if (code < 100)
        oss << "0";

    oss << code << " "; //code + separator space

    if (!cl.nick.empty())
        oss << cl.nick << " ";
    else
        oss << "* ";// otherwise '*' for unregistered clients

    oss << tail;// the rest: command name + message text
    oss << "\r\n"; // IRC line ending always in \r\n

    return oss.str();// return completed reply
}

static std::string makePrivmsgWire(const Client &from, const std::string &target, const std::string &text)
{
    std::string prefix = ":" + from.nick + "!" + from.user + "@localhost"; //sender identity
    return prefix + " PRIVMSG " + target + " :" + text + "\r\n";//full IRC message line.
}

static std::string makeNoticeWire(const Client &from, const std::string &target, const std::string &text)
{
    return makePrefix(from) + " NOTICE " + target + " :" + text + "\r\n";
}

void Server::privmsgCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 2) // PRIVMSG needs target + text
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "PRIVMSG :Not enough parameters"));
        return;
    }

    std::string target = cmd.params[0]; //first param is target (nick or #channel)
    std::string text   = cmd.params[1]; //second param is message text

    //build the message line
    std::string wire = makePrivmsgWire(cl, target, text);
    //channel message (target begins with '#')
    if (!target.empty() && target[0] == '#')
    {
        Channel *ch = _state.getChannel(target);//look up the channel
        if (!ch)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 403, target + " :No such channel"));
            return;
        }

        //sender must be a member to talk in the channel
        if (ch->members.find(cl.fd) == ch->members.end())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 404, target + " :Cannot send to channel"));
            return;
        }
        //forward to every other channel member
        for (std::map<int, ChannelMember>::iterator it = ch->members.begin();
             it != ch->members.end(); ++it)
        {
            int memberFd = it->first;//member socket fd

            if (memberFd == cl.fd)//skip sender
                continue;

            //skip if client object vanished
            if (!_state.getClient(memberFd))
                continue;

            enqueueToClient(memberFd, wire);//message to member
        }
        if (cl.capEchoMessage)
            enqueueToClient(cl.fd, wire);
        return;
    }

    //direct message to a nick
    Client *dst = _state.findClientByNick(target); //find recipient by nick
    if (!dst)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, target + " :No such nick/channel"));
        return;
    }
    if (cl.capEchoMessage && dst->fd != cl.fd)
        enqueueToClient(cl.fd, wire);
    enqueueToClient(dst->fd, wire);//queue the DM to the recipient
}

void Server::noticeCommand(Client &cl, const IrcCommand &cmd)
{
    // NOTICE <target> :text
    // do NOT send error replies (silent ignore)
    if (cmd.params.size() < 2)
        return;

    std::string target = cmd.params[0];
    std::string text   = cmd.params[1];

    if (target.empty() || text.empty())
        return;

    std::string wire = makeNoticeWire(cl, target, text);

    // channel notice
    if (!target.empty() && target[0] == '#')
    {
        Channel *ch = _state.getChannel(target);
        if (!ch)
            return;

        // in server, speaking to a channel requires membership
        // For NOTICE we enforce the same rule, but silently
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

    // direct notice to nick
    Client *dst = _state.findClientByNick(target);
    if (!dst)
        return; // silent

    if (cl.capEchoMessage && dst->fd != cl.fd)
        enqueueToClient(cl.fd, wire);
    enqueueToClient(dst->fd, wire);
}
