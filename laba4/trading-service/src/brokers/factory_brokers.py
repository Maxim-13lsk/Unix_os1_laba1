from .base import MessageBroker
from .kafka_broker import KafkaBroker
from .rabbitmq_broker import RabbitMQBroker
import os
from dotenv import load_dotenv

load_dotenv()


def get_broker() -> MessageBroker:
    """
    Фабрика: возвращает нужный брокер на основе переменной окружения.

    Использование:
        broker = get_broker()
        await broker.connect()
        await broker.publish("trade.executed", {...})

    Переключение между Kafka и RabbitMQ:
        В .env файле: MESSAGE_BROKER=kafka  или  MESSAGE_BROKER=rabbitmq
    """
    broker_type = str(os.getenv("MESSAGE_BROKER")).lower()

    if broker_type == "kafka":
        servers = str(os.getenv("KAFKA_SERVERS"))
        print(f"🏭 Создаю Kafka брокер: {servers}")
        return KafkaBroker(bootstrap_servers=servers)

    elif broker_type == "rabbitmq":
        url = str(os.getenv("RABBITMQ_URL"))
        print(f"🏭 Создаю RabbitMQ брокер: {url}")
        return RabbitMQBroker(url=url)

    else:
        raise ValueError(
            f"Неизвестный тип брокера: {broker_type}. Используй 'kafka' или 'rabbitmq'"
        )
