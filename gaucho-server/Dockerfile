FROM node:22-alpine
WORKDIR /app
COPY package.json ./
COPY src ./src
COPY public ./public
USER node
EXPOSE 4700/udp 4701/tcp
CMD ["node", "src/main.ts"]
