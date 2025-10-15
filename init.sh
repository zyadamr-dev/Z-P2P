#!/bin/bash 

sudo fuser -k 7777/udp 7778/udp 8888/tcp 8889/tcp
reset