/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Commands_channel.cpp                               :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/19 13:38:26 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/26 19:02:36 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "Server.hpp"
#include "IrcParser.hpp"

#include <sstream>
#include <cstdlib>

static std::string makePrefix(const Client &cl)
{
    return ":" + cl.nick + "!" + cl.user + "@localhost";
}

static bool isMember(Channel &ch, int fd)
{
    return ch.members.find(fd) != ch.members.end();
}

static bool isLastOperator(Channel &ch, int leavingFd)
{
    // leavingFd must be an operator for this to matter
    std::map<int, ChannelMember>::iterator it = ch.members.find(leavingFd);
    if (it == ch.members.end() || !it->second.is_operator)
        return false;

    // If there is ANY other operator, then they are NOT the last operator
    for (std::map<int, ChannelMember>::iterator jt = ch.members.begin();
         jt != ch.members.end(); ++jt)
    {
        if (jt->first == leavingFd)
            continue;
        if (jt->second.is_operator)
            return false;
    }
    return true; // no other ops found
}

static bool isOp(Channel &ch, int fd)
{
    std::map<int, ChannelMember>::iterator it = ch.members.find(fd);
    if (it == ch.members.end())
        return false;
    return it->second.is_operator;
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

static std::string trimWs(const std::string &s)
{
    const std::string ws = " \t\r\n";
    std::string::size_type b = s.find_first_not_of(ws);
    if (b == std::string::npos)
        return "";
    std::string::size_type e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

void Server::joinCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "JOIN :Not enough parameters"));
        return;
    }

    std::string chans = cmd.params[0];
    std::string keys  = (cmd.params.size() >= 2 ? cmd.params[1] : "");

    std::vector<std::string> chanList;
    std::vector<std::string> keyList;

    {
        std::stringstream ss(chans);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            if (!item.empty())
                chanList.push_back(item);
        }
    }

    if (!keys.empty())
    {
        std::stringstream ss(keys);
        std::string item;
        while (std::getline(ss, item, ','))
            keyList.push_back(item);
    }

    for (std::size_t i = 0; i < chanList.size(); ++i)
    {
        std::string chan = trimWs(chanList[i]);
        if (chan.empty())
            continue;

        std::string joinLine = "JOIN " + chan;

        if (i < keyList.size())
        {
            std::string key = trimWs(keyList[i]);
            if (!key.empty())
                joinLine += " " + key;
        }

        handleJoin(cl, joinLine);
    }
}

void Server::partCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.empty())
    {
        enqueueToClient(cl.fd,
            ":ircserv 461 " + cl.nick + " PART :Not enough parameters\r\n");
        return;
    }

    std::string channelsParam = cmd.params[0];

    std::string partMsg;
    if (cmd.params.size() > 1)
        partMsg = cmd.params[1];

    std::stringstream ss(channelsParam);
    std::string chanName;

    while (std::getline(ss, chanName, ','))
    {
        if (chanName.empty())
            continue;

        Channel *ch = findChannelOrReply(cl, chanName);
        if (!ch)
            continue;

        if (!requireMember(cl, *ch))
            continue;

        // if leaving user is the LAST operator and channel would remain non-empty,
        // refuse the PART until they hand off operator to someone else.
        if (isLastOperator(*ch, cl.fd) && ch->members.size() > 1)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 482, ch->name + " :Choose a new operator before leaving (MODE " +
                         ch->name + " +o <nick>)"));
            return;
        }

        std::string msg = ":" + cl.nick + "!" + cl.user + "@localhost PART " + ch->name;
        if (!partMsg.empty())
            msg += " :" + partMsg;
        msg += "\r\n";

        broadcastToChannel(*ch, msg);

        ch->members.erase(cl.fd);

        ch->invited.erase(cl.nick);

        if (ch->members.empty())
        {
            _state.channels.erase(ch->name);
        }
    }
}

void Server::inviteCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 2)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "INVITE :Not enough parameters"));
        return;
    }

    std::string targetNick = cmd.params[0];
    std::string chan = cmd.params[1];

    Client *target = _state.findClientByNick(targetNick);
    if (!target)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, targetNick + " :No such nick/channel"));
        return;
    }

    Channel *ch = findChannelOrReply(cl, chan);
    if (!ch)
        return;

    if (!requireMember(cl, *ch))
        return;

    if (!requireOperator(cl, *ch))
        return;

    if (isMember(*ch, target->fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 443, targetNick + " " + chan + " :is already on channel"));
        return;
    }

    ch->invited.insert(targetNick);

    enqueueToClient(target->fd,
        makePrefix(cl) + " INVITE " + targetNick + " " + chan + "\r\n");

    enqueueToClient(cl.fd, makeNumeric(cl, 341, targetNick + " " + chan));
}

void Server::kickCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 2)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "KICK :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    std::string targetNick = cmd.params[1];
    std::string reason = (cmd.params.size() >= 3 ? cmd.params[2] : "Kicked");

    Channel *ch = findChannelOrReply(cl, chan);
    if (!ch)
        return;

    if (!requireMember(cl, *ch))
        return;

    if (!requireOperator(cl, *ch))
        return;

    Client *target = _state.findClientByNick(targetNick);
    if (!target)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 401, targetNick + " :No such nick/channel"));
        return;
    }

    if (!isMember(*ch, target->fd))
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 441, targetNick + " " + chan + " :They aren't on that channel"));
        return;
    }

    std::string msg = makePrefix(cl) + " KICK " + chan + " " + targetNick + " :" + reason + "\r\n";
    broadcastToChannel(*ch, msg);

    ch->members.erase(target->fd);
    ch->invited.erase(targetNick);

    if (ch->members.empty())
        _state.channels.erase(ch->name);
}

void Server::handleTopic(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "TOPIC :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    Channel *ch = _state.getChannel(chan);

    if (!ch)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
        return;
    }

    if (!isMember(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 442, chan + " :You're not on that channel"));
        return;
    }

    if (cmd.params.size() == 1)
    {
        if (ch->topic.empty())
            enqueueToClient(cl.fd, makeNumeric(cl, 331, chan + " :No topic is set"));
        else
            enqueueToClient(cl.fd, makeNumeric(cl, 332, chan + " :" + ch->topic));
        return;
    }

    if (ch->topic_op_only && !isOp(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 482, chan + " :You're not channel operator"));
        return;
    }

    ch->topic = cmd.params[1];
    std::string msg = makePrefix(cl) + " TOPIC " + chan + " :" + ch->topic + "\r\n";
    broadcastToChannel(*ch, msg);
}

void Server::handleMode(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.size() < 1)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return;
    }

    std::string chan = cmd.params[0];
    Channel *ch = _state.getChannel(chan);

    if (!ch)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
        return;
    }

    if (!isMember(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 442, chan + " :You're not on that channel"));
        return;
    }

    if (cmd.params.size() == 1)
    {
        std::string modes = "+";
        if (ch->invite_only)
            modes += "i";
        if (ch->topic_op_only)
            modes += "t";
        if (ch->has_key)
            modes += "k";
        if (ch->user_limit >= 0)
            modes += "l";

        std::ostringstream tail;
        tail << chan << " " << modes;
        if (ch->has_key)
            tail << " " << ch->key;
        if (ch->user_limit >= 0)
            tail << " " << ch->user_limit;

        enqueueToClient(cl.fd, makeNumeric(cl, 324, tail.str()));
        return;
    }

    if (!isOp(*ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 482, chan + " :You're not channel operator"));
        return;
    }

    std::string modeStr = cmd.params[1];
    if (modeStr.empty())
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return;
    }

    ModeContext ctx;

    for (std::size_t i = 0; i < modeStr.size(); ++i)
    {
        char c = modeStr[i];

        ModeStepResult signResult = handleModeSign(cl, c, ctx);
        if (signResult == MODE_ERROR)
            return;
        if (signResult == MODE_CONTINUE)
            continue;

        if (!applyModeChar(cl, *ch, cmd, chan, c, ctx))
            return;
    }

    if (ctx.outModes.empty() || ctx.outModes == "+" || ctx.outModes == "-")
        return;

    std::string msg = makePrefix(cl) + " MODE " + chan + " " + ctx.outModes;
    for (std::size_t j = 0; j < ctx.outArgs.size(); ++j)
        msg += " " + ctx.outArgs[j];
    msg += "\r\n";

    broadcastToChannel(*ch, msg);
}

Server::ModeStepResult Server::handleModeSign(Client &cl, char c, ModeContext &ctx)
{
    if (c == '+' || c == '-')
    {
        ctx.sign = c;
        return MODE_CONTINUE;
    }

    if (ctx.sign != '+' && ctx.sign != '-')
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
        return MODE_ERROR;
    }

    if (ctx.outSign != ctx.sign)
    {
        ctx.outModes += ctx.sign;
        ctx.outSign = ctx.sign;
    }

    return MODE_APPLY;
}

bool Server::applyModeChar(Client &cl, Channel &ch, const IrcCommand &cmd, const std::string &chan, char c, ModeContext &ctx)
{
    switch (c)
    {
        case 'i':
            return applyInviteOnlyMode(ch, ctx);
        case 't':
            return applyTopicMode(ch, ctx);
        case 'k':
            return applyKeyMode(cl, ch, cmd, ctx);
        case 'l':
            return applyLimitMode(cl, ch, cmd, ctx);
        case 'o':
            return applyOperatorMode(cl, ch, cmd, chan, ctx);
        default:
            enqueueToClient(cl.fd,
                makeNumeric(cl, 472, std::string(1, c) + " :is unknown mode char to me"));
            return false;
    }
}

bool Server::applyInviteOnlyMode(Channel &ch, ModeContext &ctx)
{
    ch.invite_only = (ctx.sign == '+');
    ctx.outModes += 'i';
    return true;
}

bool Server::applyTopicMode(Channel &ch, ModeContext &ctx)
{
    ch.topic_op_only = (ctx.sign == '+');
    ctx.outModes += 't';
    return true;
}

bool Server::applyKeyMode(Client &cl, Channel &ch, const IrcCommand &cmd, ModeContext &ctx)
{
    if (ctx.sign == '+')
    {
        if (ctx.argi >= cmd.params.size())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        ch.has_key = true;
        ch.key = cmd.params[ctx.argi];
        ctx.outModes += 'k';
        ctx.outArgs.push_back(cmd.params[ctx.argi]);
        ++ctx.argi;
        return true;
    }

    ch.has_key = false;
    ch.key.clear();
    ctx.outModes += 'k';
    return true;
}

bool Server::applyLimitMode(Client &cl, Channel &ch, const IrcCommand &cmd, ModeContext &ctx)
{
    if (ctx.sign == '+')
    {
        if (ctx.argi >= cmd.params.size())
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        int lim = std::atoi(cmd.params[ctx.argi].c_str());
        if (lim <= 0)
        {
            enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
            return false;
        }

        ch.user_limit = lim;
        ctx.outModes += 'l';
        ctx.outArgs.push_back(cmd.params[ctx.argi]);
        ++ctx.argi;
        return true;
    }

    ch.user_limit = -1;
    ctx.outModes += 'l';
    return true;
}

bool Server::applyOperatorMode(Client &cl, Channel &ch, const IrcCommand &cmd, const std::string &chan, ModeContext &ctx)
{
    if (ctx.argi >= cmd.params.size())
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 461, "MODE :Not enough parameters"));
        return false;
    }

    std::string nick = cmd.params[ctx.argi];
    Client *target = _state.findClientByNick(nick);

    if (!target || !isMember(ch, target->fd))
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 441, nick + " " + chan + " :They aren't on that channel"));
        return false;
    }

    _state.setOperator(ch, target->fd, (ctx.sign == '+'));
    ctx.outModes += 'o';
    ctx.outArgs.push_back(nick);
    ++ctx.argi;
    return true;
}

void Server::namesCommand(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.empty())
        return;

    std::string channelName = cmd.params[0];

    std::map<std::string, Channel>::iterator it =
    _state.channels.find(channelName);

    if (it == _state.channels.end())
    {
        enqueueToClient(cl.fd, ":ircserv 366 " + cl.nick + " " + channelName + " :End of /NAMES list.\r\n");
        return;
    }
    sendNamesReply(cl, it->second);
}

Channel *Server::findChannelOrReply(Client &cl, const std::string &chan)
{
    Channel *ch = _state.getChannel(chan);
    if (!ch)
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 403, chan + " :No such channel"));
        return NULL;
    }
    return ch;
}

bool Server::requireMember(Client &cl, Channel &ch)
{
    if (!isMember(ch, cl.fd))
    {
        enqueueToClient(cl.fd,
            makeNumeric(cl, 442, ch.name + " :You're not on that channel"));
        return false;
    }
    return true;
}

bool Server::requireOperator(Client &cl, Channel &ch)
{
    if (!isOp(ch, cl.fd))
    {
        enqueueToClient(cl.fd, makeNumeric(cl, 482, ch.name + " :You're not channel operator"));
        return false;
    }
    return true;
}
