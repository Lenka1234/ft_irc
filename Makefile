NAME    := ircserv
BOT_NAME := trillian_astra

CC      := c++
CFLAGS  := -Wall -Wextra -Werror -std=c++98
RM      := rm -f

GREEN   := \033[0;32m
RED     := \033[0;31m
NC      := \033[0m

SRCDIR  := src
INCDIR  := include
OBJDIR  := objs
BOTDIR  := bot
BOTOBJDIR := objs_bot


SRCS    := main.cpp \
           Server.cpp \
           Framing.cpp \
           ServerState.cpp \
		   Commands_channel.cpp \
		   Commands_dispatch.cpp \
		   Commands_message.cpp \
		   Channel.cpp \
		   IrcParser.cpp

OBJS    := $(addprefix $(OBJDIR)/, $(SRCS:.cpp=.o))
INC     := -I$(INCDIR)

BOT_SRCS := main.cpp \
            Bot.cpp \
			Bot_utils.cpp

BOT_OBJS := $(addprefix $(BOTOBJDIR)/, $(BOT_SRCS:.cpp=.o))

BOT_INC := -I$(INCDIR) -I$(BOTDIR)

BOT_LINK_OBJS := $(OBJDIR)/Framing.o $(OBJDIR)/IrcParser.o

all: $(NAME)

bonus: $(BOT_NAME)

$(NAME): $(OBJS)
	@echo "$(GREEN)[Linking]$(NC) $@"
	@$(CC) $(CFLAGS) $(OBJS) -o $(NAME)

$(BOT_NAME): $(BOT_OBJS) $(BOT_LINK_OBJS)
	@echo "$(GREEN)[Linking bonus]$(NC) $@"
	@$(CC) $(CFLAGS) $(BOT_OBJS) $(BOT_LINK_OBJS) -o $(BOT_NAME)

$(OBJDIR)/%.o: $(SRCDIR)/%.cpp | $(OBJDIR)
	@echo "$(GREEN)[Compiling]$(NC) $<"
	@$(CC) $(CFLAGS) $(INC) -c $< -o $@

$(BOTOBJDIR)/%.o: $(BOTDIR)/%.cpp | $(BOTOBJDIR)
	@echo "$(GREEN)[Compiling bonus]$(NC) $<"
	@$(CC) $(CFLAGS) $(BOT_INC) -c $< -o $@

$(OBJDIR):
	@mkdir -p $(OBJDIR)

$(BOTOBJDIR):
	@mkdir -p $(BOTOBJDIR)

clean:
	@echo "$(RED)[Cleaning objects]$(NC)"
	@$(RM) $(OBJS) $(BOT_OBJS) $(BOT_LINK_OBJS)
	@rmdir $(OBJDIR) 2>/dev/null || true
	@rmdir $(BOTOBJDIR) 2>/dev/null || true

fclean: clean
	@echo "$(RED)[Cleaning binary]$(NC)"
	@$(RM) $(NAME) $(BOT_NAME)

re: fclean all

.PHONY: all bonus clean fclean re
