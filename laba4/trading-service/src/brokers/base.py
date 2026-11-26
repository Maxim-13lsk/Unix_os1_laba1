from abc import ABC, abstractmethod
from typing import Dict, Any, Optional, Callable
from enum import StrEnum

class WhoNow(StrEnum):
    producer = "producer"
    consumer = "consumer"


class MessageBroker(ABC):
    """
    Абстрактный интерфейс брокера сообщений.

    Реализуй этот интерфейс для любого брокера:
    Kafka, RabbitMQ, Redis Streams, NATS и т.д.
    """

    @abstractmethod
    async def connect(self, who_connect: WhoNow, topic: Optional[str] = None) -> None:
        """
        Подключиться к брокеру

        Args:
            who_connect (WhoNow): producer или consumer
            topic (Optional): Название топика/очереди
        """

        pass

    @abstractmethod
    async def disconnect(self, who_disconnect: WhoNow) -> None:
        """Отключиться от брокера"""
        pass

    @abstractmethod
    async def publish(self, topic: str, message: Dict[str, Any]) -> None:
        """
        Опубликовать сообщение в топик/очередь

        Args:
            topic: Название топика (Kafka) или очереди (RabbitMQ)
            message: Словарь с данными (будет сериализован в JSON)
        """
        pass

    @abstractmethod
    async def consume(self, callback: Callable) -> None:
        """
        Слушать сообщения из топика/очереди

        Args:
            callback: Функция для обработки каждого сообщения
        """
        pass

    @property
    @abstractmethod
    def broker_type(self) -> str:
        """Возвращает тип брокера: 'kafka' или 'rabbitmq'"""
        pass
