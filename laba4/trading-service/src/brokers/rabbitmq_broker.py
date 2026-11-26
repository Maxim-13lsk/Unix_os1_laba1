from .base import MessageBroker
from typing import Dict, Any, Callable
import json
import asyncio


class RabbitMQBroker(MessageBroker):
    """
    Реализация брокера для RabbitMQ.

    Требует: pip install aio-pika
    """

    def __init__(self, url: str):
        self.url = url
        self._connection = None
        self._channel = None

    @property
    def broker_type(self) -> str:
        return "rabbitmq"

    async def connect(self) -> None:
        import aio_pika

        self._connection = await aio_pika.connect_robust(self.url)
        self._channel = await self._connection.channel()
        print(f"🔌 [RabbitMQ] Подключено к {self.url}")

    async def disconnect(self) -> None:
        if self._channel:
            await self._channel.close()
        if self._connection:
            await self._connection.close()
        print("🔌 [RabbitMQ] Отключено")

    async def publish(self, topic: str, message: Dict[str, Any]) -> None:
        """Отправить сообщение в RabbitMQ очередь"""
        import aio_pika

        if not self._channel:
            raise ConnectionError("RabbitMQ не подключён. Вызови connect()")

        # В RabbitMQ сначала объявляем очередь
        await self._channel.declare_queue(topic, durable=True)

        await self._channel.default_exchange.publish(
            aio_pika.Message(
                body=json.dumps(message).encode("utf-8"),
                content_type="application/json",
                delivery_mode=aio_pika.DeliveryMode.PERSISTENT,  # Сохранять на диск
            ),
            routing_key=topic,
        )
        print(f"📨 [RabbitMQ] Опубликовано в '{topic}': {json.dumps(message)[:100]}")

    async def consume(self, topic: str, callback: Callable) -> None:
        """Слушать RabbitMQ очередь"""
        import aio_pika

        if not self._channel:
            raise ConnectionError("RabbitMQ не подключён. Вызови connect()")

        queue = await self._channel.declare_queue(topic, durable=True)
        print(f"👂 [RabbitMQ] Слушаю очередь '{topic}'")

        async with queue.iterator() as queue_iter:
            async for message in queue_iter:
                async with message.process():  # Auto-ack
                    data = json.loads(message.body.decode("utf-8"))
                    await callback(data)
