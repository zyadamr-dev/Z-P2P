FROM debian:stable-slim

RUN apt update && apt install -y build-essential gcc net-tools iproute2 iputils-ping

WORKDIR /app

COPY . .

RUN gcc -o p2p main.c net.c 

EXPOSE 7777/udp
EXPOSE 8888/tcp

CMD ["./p2p", "r"]