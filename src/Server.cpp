#include "../include/Server.hpp"

Server::Server(int port, const std::string &password)
	: _port(port), _password(password), _server_fd(-1)
{
}

Server::~Server()
{
	if (_server_fd >= 0)
		close(_server_fd);
}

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

	std::cout << "Server listening on port " << _port << std::endl;
}

//void Server::start()
//{
//	while (true)
//	{
//		int ret = poll(&_pollFds[0], _pollFds.size(), -1);
//		if (ret < 0)
//		{
//			if (errno == EINTR)
//				continue;
//			std::cerr << "poll failed: " << strerror(errno) << "\n";
//			break;
//		}

//		if (_pollFds[0].revents & POLLIN)
//			acceptClient();

//		for (size_t i = 1; i < _pollFds.size(); ++i)
//		{
//			int fd = _pollFds[i].fd;

//			if (_pollFds[i].revents & (POLLHUP | POLLERR | POLLNVAL))
//			{
//				removeClient(fd);
//				--i;
//				continue;
//			}

//			if (_pollFds[i].revents & POLLIN)
//			{
//				handleClient(fd);
//				if (i < _pollFds.size() && _pollFds[i].fd != fd)
//					--i;
//			}
//		}
//	}
//}

void Server::start()
{
	while (true)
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

bool Server::popLine(std::string &buffer, std::string &line)
{
	std::string::size_type pos = buffer.find("\r\n");
	if (pos == std::string::npos)
		return false;

	line = buffer.substr(0, pos);
	buffer.erase(0, pos + 2);
	return true;
}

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
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return;

		std::cerr << "recv error fd=" << fd << ": " << strerror(errno) << "\n";
		removeClient(fd);
		return;
	}

	cl.inbuf.append(buf, n);

//	std::string line;
//	while (popLine(cl.inbuf, line))
//	{
//		//std::cout << "fd=" << fd << " LINE: [" << line << "]\n";

//		//std::string echo = line + "\r\n";
//		//(void)send(fd, echo.c_str(), echo.size(), 0);

//		// later instead of echo _dispatcher.dispatch(cl, line);
//		//while (popLine(cl.inbuf, line))
//		processLine(cl, line);
//{
//			//std::cout << "fd=" << fd << " LINE: [" << line << "]\n";
//	// _dispatcher.dispatch(cl, line);
//}
	//}
	std::vector<std::string> lines = Framing::extractLines(cl.inbuf);

	for (size_t i = 0; i < lines.size(); ++i)
		{
			processLine(cl, lines[i]);
		}
}

void Server::acceptClient()
{
	while (true)
	{
		struct sockaddr_in clientAddr;
		socklen_t len = sizeof(clientAddr);

		int client_fd = accept(_server_fd, (struct sockaddr *)&clientAddr, &len);
		if (client_fd < 0)
		{
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				break;
			std::cerr << "accept failed: " << strerror(errno) << "\n";
			break;
		}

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

		std::cout << "New client connected fd=" << client_fd << "\n";

		const std::string hello = ":ircserv NOTICE * :connected\r\n";
		(void)send(client_fd, hello.c_str(), hello.size(), 0);
	}
}

//void Server::removeClient(int fd)
//{
//	close(fd);

//	for (size_t i = 0; i < _pollFds.size(); ++i)
//	{
//		if (_pollFds[i].fd == fd)
//		{
//			_pollFds.erase(_pollFds.begin() + i);
//			break;
//		}
//	}

//	_state.clients.erase(fd);
//}


void Server::removeClient(int fd)
{
	for (std::map<std::string, Channel>::iterator it = _state.channels.begin();
		 it != _state.channels.end(); )
	{
		it->second.members.erase(fd);

		if (it->second.members.empty())
			_state.channels.erase(it++);
		else
			++it;
	}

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

//void Server::sendToClient(int fd, const std::string &msg)
//{
//	(void)send(fd, msg.c_str(), msg.size(), 0);
//}

void Server::enqueueToClient(int fd, const std::string &msg)
{
	Client *cl = _state.getClient(fd);
	if (!cl)
		return;

	cl->outbuf += msg;
}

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
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return;
		removeClient(fd);
		return;
	}

	if (sent == 0)
		return;

	cl->outbuf.erase(0, sent);
}


void Server::processLine(Client &cl, const std::string &line)
{
	std::cout << "fd=" << cl.fd << " LINE: [" << line << "]\n";

	if (line.compare(0, 5, "PASS ") == 0)
	{
		std::string pass = line.substr(5);
		if (pass == _password)
			cl.pass_ok = true;
		return;
	}

	if (line.compare(0, 5, "NICK ") == 0)
	{
		cl.nick = line.substr(5);
		tryRegister(cl);
		return;
	}

	if (line.compare(0, 5, "USER ") == 0)
	{
		// USER <username> 0 * :<realname>
		std::istringstream iss(line);
		std::string cmd;
		std::string username;
		std::string mode;
		std::string unused;

		iss >> cmd >> username >> mode >> unused;
		cl.user = username;

		std::string rest;
		std::getline(iss, rest);

		if (!rest.empty() && rest[0] == ' ')
			rest.erase(0, 1);
		if (!rest.empty() && rest[0] == ':')
			rest.erase(0, 1);

		cl.realname = rest;

		tryRegister(cl);
		return;
	}

	if (line.compare(0, 5, "JOIN ") == 0)
		{
			handleJoin(cl, line);
			return;
		}

	if (line.compare(0, 7, "CAP LS ") == 0)
	{
		//
		return;
	}
	if (line.compare(0, 5, "PING ") == 0)
		{
			//sendToClient(cl.fd, "PONG " + line.substr(5) + "\r\n");
			enqueueToClient(cl.fd, "PONG " + line.substr(5) + "\r\n");
			return;
		}
}

void Server::tryRegister(Client &cl)
{
	if (cl.registered)
		return;

	if (!cl.pass_ok)
		return;

	if (cl.nick.empty())
		return;

	if (cl.user.empty())
		return;

	cl.registered = true;

	//sendToClient(cl.fd, ":ircserv 001 " + cl.nick +
	//	" :Welcome to the Internet Relay Network " + cl.nick + "\r\n");
	enqueueToClient(cl.fd, ":ircserv 001 " + cl.nick +
		" :Welcome to the Internet Relay Network " + cl.nick + "\r\n");

}

void Server::broadcastToChannel(Channel &ch, const std::string &msg)
{
	for (std::map<int, ChannelMember>::iterator it = ch.members.begin();
		 it != ch.members.end(); ++it)
	{
		//sendToClient(it->first, msg);
		enqueueToClient(it->first, msg);
	}
}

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

	//sendToClient(cl.fd, ":ircserv 353 " + cl.nick + " = " + ch.name + " :" + names + "\r\n");
	//sendToClient(cl.fd, ":ircserv 366 " + cl.nick + " " + ch.name + " :End of /NAMES list.\r\n");
	enqueueToClient(cl.fd, ":ircserv 353 " + cl.nick + " = " + ch.name + " :" + names + "\r\n");
	enqueueToClient(cl.fd, ":ircserv 366 " + cl.nick + " " + ch.name + " :End of /NAMES list.\r\n");
}

void Server::handleJoin(Client &cl, const std::string &line)
{
	if (!cl.registered)
		return;

	if (line.size() <= 5)
		return;

	std::string channelName = line.substr(5);

	if (channelName.empty())
		return;

	if (channelName[0] != '#')
		return;

	Channel &ch = _state.getOrCreateChannel(channelName);

	bool firstMember = ch.members.empty();

	if (!_state.addMember(ch, cl.fd))
		return;

	if (firstMember)
		_state.setOperator(ch, cl.fd, true);

	std::string joinMsg = ":" + cl.nick + "!" + cl.user + "@localhost JOIN " + ch.name + "\r\n";

	broadcastToChannel(ch, joinMsg);
	sendNamesReply(cl, ch);
}
