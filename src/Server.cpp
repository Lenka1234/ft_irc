/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Server.cpp                                         :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/04/20 11:10:24 by lhusarov          #+#    #+#             */
/*   Updated: 2026/04/26 19:02:39 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include "../include/Server.hpp"
#include "../include/Logger.hpp"

/*CAP utils*/
static std::string stripLeadingColon(const std::string &s)
{
    if (!s.empty() && s[0] == ':')
        return s.substr(1);
    return s;
}

static std::vector<std::string> splitBySpace(const std::string &s)
{
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string token;
    while (iss >> token)
        out.push_back(token);
    return out;
}

Server::Server(int port, const std::string &password)
	: _port(port), _password(password), _server_fd(-1)
{
}

Server::~Server()
{
	for (size_t i = 0; i < _pollFds.size(); ++i)
	{
		if (_pollFds[i].fd >= 0)
			close(_pollFds[i].fd);
	}

    _pollFds.clear();
    _state.clients.clear();
    _state.channels.clear();

    std::cout << "\nServer shut down cleanly\n";
}

/**
 * @brief Create and prepare the listening socket of the IRC server.
 * @note The listening socket is stored in _server_fd.
 * @note The socket is non-blocking, so accept() can be safely used
 *       inside the poll-driven event loop.
 */
void Server::initSocket()
{
	_server_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (_server_fd < 0)
	{
		std::cerr << "Error: socket creation failed\n";
		exit(1);
	}

	int opt = 1;
	if (setsockopt(_server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
	{
		std::cerr << "Error: setsockopt failed\n";
		exit(1);
	}

	if (fcntl(_server_fd, F_SETFL, O_NONBLOCK) < 0)
	{
		std::cerr << "Error: fcntl failed\n";
		exit(1);
	}

	memset(&_serverAddr, 0, sizeof(_serverAddr));

	_serverAddr.sin_family = AF_INET;
	_serverAddr.sin_addr.s_addr = INADDR_ANY;
	_serverAddr.sin_port = htons(_port);

	if (bind(_server_fd, (struct sockaddr *)&_serverAddr, sizeof(_serverAddr)) < 0)
	{
		std::cerr << "Error: bind failed\n";
		exit(1);
	}

	if (listen(_server_fd, SOMAXCONN) < 0)
	{
		std::cerr << "Error: listen failed\n";
		exit(1);
	}

	pollfd pfd;
	pfd.fd = _server_fd;
	pfd.events = POLLIN;
	pfd.revents = 0;

	_pollFds.push_back(pfd);

	std::cout << "Server listening on port " << _port << "\n";
}

/**
 * @brief Main event loop of the IRC server.
 * The loop accepts new clients, reads commands, and flushes
 * queued messages when sockets become writable.
 */
void Server::start()
{
	while (g_running)
	{
		_pollFds[0].events = POLLIN;
		_pollFds[0].revents = 0;

		for (size_t i = 1; i < _pollFds.size(); ++i)
		{
			int fd = _pollFds[i].fd;
			Client *cl = _state.getClient(fd);

			_pollFds[i].events = POLLIN;
			_pollFds[i].revents = 0;

			if (cl && !cl->outbuf.empty())
				_pollFds[i].events |= POLLOUT;
		}

		int ret = poll(&_pollFds[0], _pollFds.size(), -1);
		if (ret < 0)
		{
			if (errno == EINTR)
				continue;
			std::cerr << "poll failed: " << strerror(errno) << "\n";
			break;
		}

		if (_pollFds[0].revents & POLLIN)
			acceptClient();

		for (size_t i = 1; i < _pollFds.size(); ++i)
		{
			int fd = _pollFds[i].fd;

			if (_pollFds[i].revents & (POLLHUP | POLLERR | POLLNVAL))
			{
				removeClient(fd);
				--i;
				continue;
			}

			bool removed = false;

			if (_pollFds[i].revents & POLLIN)
			{
				handleClient(fd);
				if (i >= _pollFds.size() || _pollFds[i].fd != fd)
				{
					--i;
					removed = true;
				}
			}

			if (!removed && (_pollFds[i].revents & POLLOUT))
			{
				flushClient(fd);
				if (i >= _pollFds.size() || _pollFds[i].fd != fd)
					--i;
			}
		}
	}
}

/**
 * @brief Read incoming data from one client socket and process complete IRC lines.
 * @param fd File descriptor of the client socket that became readable.
 *
 * @note This function does not parse partial IRC commands directly. Partial
 *       data remains stored in Client::inbuf until Framing::extractLines()
 *       finds a full "\r\n"-terminated line.
 * @note The function assumes the socket is in non-blocking mode.
 */
void Server::handleClient(int fd)
{
	std::map<int, Client>::iterator it = _state.clients.find(fd);
	if (it == _state.clients.end())
	{
		removeClient(fd);
		return;
	}

	Client &cl = it->second;

	char buf[513];
	memset(buf, 0, sizeof(buf));

	int n = recv(fd, buf, 512, 0);
	if (n == 0)
	{
		std::cout << "Client disconnected fd=" << fd << "\n";
		removeClient(fd);
		return;
	}
	if (n < 0)
	{
		std::cerr << "recv error fd=" << fd << ": " << strerror(errno) << "\n";
		removeClient(fd);
		return;
	}

	cl.inbuf.append(buf, n);
	std::vector<std::string> lines = Framing::extractLines(cl.inbuf);

	for (size_t i = 0; i < lines.size(); ++i)
		{
			processLine(cl, lines[i]);
			if (!_state.hasClient(fd))
				return;
		}
}

/**
 * @brief Accept all pending incoming client connections.
 * @note Each client is identified by its socket file descriptor (fd),
 *       which is used as the key in the clients map.
 * @note The socket is configured as non-blocking so that recv() and send()
 *       can be safely used inside the poll-driven event loop.
 * @warning The initial greeting is currently sent directly with send().
 *          Later versions may enqueue this message in the client's outbuf
 *          to fully integrate with the write queue mechanism.
 */
void Server::acceptClient()
{
	while (true)
	{
		struct sockaddr_in clientAddr;
		socklen_t len = sizeof(clientAddr);

		int client_fd = accept(_server_fd, (struct sockaddr *)&clientAddr, &len);
		if (client_fd < 0)
			break;

		if (fcntl(client_fd, F_SETFL, O_NONBLOCK) < 0)
		{
			std::cerr << "fcntl(O_NONBLOCK) client failed\n";
			close(client_fd);
			continue;
		}

		pollfd pfd;
		pfd.fd = client_fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		_pollFds.push_back(pfd);

		_state.clients.insert(std::make_pair(client_fd, Client(client_fd)));
		std::cout << "New client connected fd=" << client_fd << std::endl;
	}
}

/**
 * @brief Disconnect a client and clean up all server state related to it.
 * @param fd File descriptor of the client to disconnect.
 */
// void Server::removeClient(int fd)
// {
// 	for (std::map<std::string, Channel>::iterator it = _state.channels.begin();
// 		 it != _state.channels.end(); )
// 	{
// 		it->second.members.erase(fd);

// 		if (it->second.members.empty())
// 			_state.channels.erase(it++);
// 		else
// 			++it;
// 	}
// 	close(fd);
// 	for (size_t i = 0; i < _pollFds.size(); ++i)
// 	{
// 		if (_pollFds[i].fd == fd)
// 		{
// 			_pollFds.erase(_pollFds.begin() + i);
// 			break;
// 		}
// 	}
// 	_state.clients.erase(fd);
// }

void Server::removeClient(int fd)
{
    Client *cl = _state.getClient(fd);

    if (cl && !cl->nick.empty())
    {
        std::string msg = ":" + cl->nick + "!" + cl->user +
                          "@localhost QUIT :Client disconnected\r\n";

        for (std::map<std::string, Channel>::iterator it = _state.channels.begin();
             it != _state.channels.end(); ++it)
        {
            if (it->second.members.find(fd) == it->second.members.end())
                continue;

            for (std::map<int, ChannelMember>::iterator mit = it->second.members.begin();
                 mit != it->second.members.end(); ++mit)
            {
                if (mit->first != fd)
                    enqueueToClient(mit->first, msg);
            }
        }
    }

    _state.removeClientFromAllChannels(fd);

    close(fd);

    for (size_t i = 0; i < _pollFds.size(); ++i)
    {
        if (_pollFds[i].fd == fd)
        {
            _pollFds.erase(_pollFds.begin() + i);
            break;
        }
    }

    _state.clients.erase(fd);
}


/**
 * @brief Queue a message for a client without sending immediately.
 * @param fd   File descriptor of the client socket.
 * @param msg  IRC message to send (must already include "\r\n").
 */
void Server::enqueueToClient(int fd, const std::string &msg)
{
	Client *cl = _state.getClient(fd);
	if (!cl)
		return;

	cl->outbuf += msg;
}

/**
 * @brief Try to send pending data from a client's output buffer.
 * @param fd  Client socket file descriptor.
 */
void Server::flushClient(int fd)
{
	Client *cl = _state.getClient(fd);
	if (!cl)
		return;

	if (cl->outbuf.empty())
		return;

	ssize_t sent = send(fd, cl->outbuf.c_str(), cl->outbuf.size(), 0);
	if (sent < 0)
	{
		std::cerr << "send error fd=" << fd << ": " << strerror(errno) << "\n";
		removeClient(fd);
		return;
	}

	if (sent == 0)
		return;

	cl->outbuf.erase(0, sent);
}
/**
 * @brief Handle IRC CAP (capability negotiation) commands.
 * @param cl   Reference to the client performing capability negotiation.
 * @param cmd  Parsed IRC command containing the CAP subcommand and parameters.
 */
void Server::handleCap(Client &cl, const IrcCommand &cmd)
{
    if (cmd.params.empty())
        return;

    std::string subcmd = cmd.params[0];

    if (subcmd == "LS")
    {
        cl.capActive = true;
        LOG("[CAP] LS from fd=" << cl.fd);
        enqueueToClient(cl.fd, ":ircserv CAP * LS :echo-message\r\n");
        return;
    }

    if (subcmd == "REQ")
    {
        cl.capActive = true;

        if (cmd.params.size() < 2)
            return;

        std::string caps = stripLeadingColon(cmd.params[1]);
        LOG("[CAP] REQ from fd=" << cl.fd << " caps=" << caps);

        std::vector<std::string> requested = splitBySpace(caps);
        bool supported = true;
        bool enableEcho = false;

        for (size_t i = 0; i < requested.size(); ++i)
        {
            if (requested[i] == "echo-message")
                enableEcho = true;
            else
                supported = false;
        }

        if (supported)
        {
            cl.capEchoMessage = enableEcho;
            LOG("[CAP] echo-message enabled for fd=" << cl.fd);
            enqueueToClient(cl.fd, ":ircserv CAP * ACK :" + caps + "\r\n");
        }
        else
        {
            enqueueToClient(cl.fd, ":ircserv CAP * NAK :" + caps + "\r\n");
        }
        return;
    }

    if (subcmd == "END")
    {
        cl.capActive = false;
        LOG("[CAP] END from fd=" << cl.fd);
        tryRegister(cl);
        return;
    }
}







