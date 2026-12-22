FROM node:24-alpine

ENV NODE_ENV=production \
    COLLECTOR_DB_PATH=/var/lib/pixovue/atlas.sqlite \
    PORT=8080

WORKDIR /app
COPY collector/package.json ./collector/package.json
COPY collector/core.ts ./collector/core.ts
COPY collector/src ./collector/src
COPY server/src/internet-health ./server/src/internet-health

RUN addgroup -S -g 10001 collector \
 && adduser -S -D -H -u 10001 -G collector collector \
 && mkdir -p /var/lib/pixovue \
 && chown -R collector:collector /var/lib/pixovue

USER 10001:10001
EXPOSE 8080
STOPSIGNAL SIGTERM
CMD ["node", "--experimental-strip-types", "collector/src/main.ts"]
