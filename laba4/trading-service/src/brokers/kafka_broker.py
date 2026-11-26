from .base import MessageBroker, WhoNow
from typing import Dict, Any, Callable, Optional
import json
from aiokafka import AIOKafkaProducer, AIOKafkaConsumer
import asyncio


class KafkaBroker(MessageBroker):
    """
    Реализация брокера для Apache Kafka.

    Требует: pip install aiokafka/ uv add aiokafka
    """

    def __init__(self, bootstrap_servers: str):
        self.bootstrap_servers = bootstrap_servers
        self._producer = None
        self._consumer = None

    @property
    def broker_type(self) -> str:
        return "kafka"

    async def connect(self, who_connect: WhoNow, topic: Optional[str] = None) -> None:

        if who_connect.value == "producer":
            self._producer = AIOKafkaProducer(
                bootstrap_servers=self.bootstrap_servers,
                value_serializer=lambda v: json.dumps(v).encode('utf-8')
            )
            await self._producer.start()  # type: ignore[attr-defined]

            print(f"🔌 [Kafka] Подключено к {self.bootstrap_servers}")

        elif who_connect.value == "consumer":
            self._consumer = AIOKafkaConsumer(
                topic,
                bootstrap_servers=self.bootstrap_servers,
                value_deserializer=lambda m: json.loads(m.decode('utf-8'))
            )
            await self._consumer.start()  # type: ignore[attr-defined]

            print(f"👂 [Kafka] Слушаю топик '{topic}'")

    async def disconnect(self, who_disconnect: WhoNow) -> None:
        if who_disconnect.value == "producer":
            await self._producer.stop()  # type: ignore[attr-defined]
        elif who_disconnect.value == "consumer":
            await self._consumer.stop()  # type: ignore[attr-defined]

        print(f"🔌 [Kafka] Отключено от {self.bootstrap_servers}")

    async def publish(self, topic: str, message: Dict[str, Any]) -> None:
        """Отправить сообщение в Kafka топик"""
        if not self._producer:
            raise ConnectionError("Kafka producer не подключён. Вызови connect()")
        try:
            await self._producer.send_and_wait(
                topic,
                message,
                key="notification_for_order".encode('utf-8'),
            )
        except Exception:
            print(f"❌ Не удалось опубликовать сообщение в topic={topic}")
            raise

        print(f"📨 [Kafka] Опубликовано в '{topic}': {json.dumps(message)}")

    async def consume(self, callback: Callable) -> None:
        """Слушать Kafka топик"""
        if not self._consumer:
            raise ConnectionError("Kafka consumer не подключён. Вызови connect()")
        try:
            async for msg in self._consumer:  # type: ignore[attr-defined]
                await callback(msg.value)
        except Exception as e:
            print(e)
