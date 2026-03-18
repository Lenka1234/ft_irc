#include "../include/Server.hpp"

/**
 * @brief Handle the IRC JOIN command for a client.
 *
 * This function processes a JOIN request and adds the client to the
 * specified channel if the command is valid.
 *
 * The function performs the following steps:
 * - verifies that the client is fully registered
 * - extracts the channel name from the command line
 * - checks that the channel name is valid and begins with '#'
 * - creates the channel if it does not already exist
 * - adds the client to the channel membership list
 * - assigns operator status if the client is the first member
 * - broadcasts the JOIN message to all channel members
 * - sends the NAMES reply to the joining client
 *
 * The JOIN message follows the standard IRC format:
 *
 *     :nick!user@host JOIN #channel
 *
 * After joining, the client receives the list of current channel
 * members via the numeric replies 353 (RPL_NAMREPLY) and
 * 366 (RPL_ENDOFNAMES).
 *
 * @param cl   The client issuing the JOIN command.
 * @param line The raw IRC command line received from the client.
 *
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

	//Parse: JOIN #chan [key]
	std::istringstream iss(line.substr(5));
	std::string	channelName;
	std::string providedKey;
	iss >> channelName >> providedKey;

	if (channelName.empty())
		return;

	if (channelName[0] != '#')
		return;

	Channel &ch = _state.getOrCreateChannel(channelName);

	// ---- +l user limit ----
    if (ch.user_limit >= 0 && (int)ch.members.size() >= ch.user_limit)
    {
        enqueueToClient(cl.fd, ":ircserv 471 " + cl.nick + " " + ch.name +
            " :Cannot join channel (+l)\r\n");
        return;
    }

    // ---- +i invite-only ----
    if (ch.invite_only && ch.invited.find(cl.nick) == ch.invited.end())
    {
        enqueueToClient(cl.fd, ":ircserv 473 " + cl.nick + " " + ch.name +
            " :Cannot join channel (+i)\r\n");
        return;
    }

    // ---- +k key ----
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

	//if they are invited, consume the invite once they successfully join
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
 *
 * When a client joins a channel, the server must provide the list of
 * currently connected users in that channel. This is done using the
 * standard IRC numeric replies:
 *
 * - 353 RPL_NAMREPLY : contains the list of nicknames in the channel
 * - 366 RPL_ENDOFNAMES : indicates that the list transmission is complete
 *
 * This function iterates over all members of the given channel and
 * constructs the nickname list. If a member is marked as a channel
 * operator, the nickname is prefixed with '@' as required by the IRC
 * protocol.
 *
 * The resulting messages are appended to the requesting client's
 * output buffer using enqueueToClient(), so they will be sent later
 * by the poll-driven write queue mechanism.
 *
 * @param cl The client requesting the channel member list.
 * @param ch The channel whose member list should be sent.
 *
 * @note Each nickname in the list is separated by spaces.
 * @note Operator nicknames are prefixed with '@'.
 * @note The message format follows the IRC specification for
 *       RPL_NAMREPLY (353) and RPL_ENDOFNAMES (366).
 */
void Server::sendNamesReply(Client &cl, Channel &ch)
{
	std::string names;

	for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
		 it != ch.members.end(); ++it)
	{
		Client *member = _state.getClient(it->first);
		if (!member)
			continue;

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
 *
 * This function iterates over all clients currently registered as members
 * of the specified channel and queues the given message for each of them.
 *
 * Instead of sending the message immediately, it is appended to each
 * client's output buffer using enqueueToClient(). The data will later
 * be transmitted by the poll-driven write queue mechanism when the
 * corresponding socket becomes writable.
 *
 * This function is typically used for channel events such as:
 * - JOIN notifications
 * - PART notifications
 * - channel messages (PRIVMSG)
 * - other channel-wide updates
 *
 * @param ch  Reference to the channel whose members should receive the message.
 * @param msg IRC-formatted message to broadcast (must already include "\r\n").
 *
 * @note Each channel member is identified by its socket file descriptor,
 *       which is used as the key in Channel::members.
 * @note The function does not check whether a client is the sender; if
 *       exclusion is needed, it must be handled by the caller.
 */
void Server::broadcastToChannel(Channel &ch, const std::string &msg)
{
	for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
		 it != ch.members.end(); ++it)
	{
		enqueueToClient(it->first, msg);
	}
}
