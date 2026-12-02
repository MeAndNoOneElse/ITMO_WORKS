/* Определения, общие для XML-фильтра и его загрузчика. */
#ifndef LAB_XML_H
#define LAB_XML_H

#include <linux/types.h>

enum xml_reason {
  XML_NONE = 0,
  XML_DECLARATION = 1,  /* "<?xml " в любом месте нагрузки */
  XML_CONTENT_TYPE = 2, /* HTTP Content-Type с подтипом xml или суффиксом +xml */
  XML_ROOT_ELEMENT = 3, /* документ начинается с тега, не являющегося <html> */
  XML_UTF16 = 4,        /* BOM UTF-16 и '<' в начале документа */
  XML_REASON_MAX
};

struct xml_event { /* одно срабатывание детектора */
  __u32 saddr, daddr;     /* сетевой порядок байт */
  __u16 sport, dport;     /* хостовый порядок; 0, если заголовка L4 в пакете нет */
  __u16 payload_len;
  __u16 match_offset;     /* на каком байте нагрузки сработала сигнатура */
  __u8 protocol;
  __u8 reason;
  __u8 blocked;
  __u8 pad;
};

/* Индексы карты counters. */
enum { CNT_INSPECTED, CNT_DETECTED, CNT_BLOCKED, CNT_EVENTS_LOST, CNT_REASON_BASE, CNT_MAX = CNT_REASON_BASE + XML_REASON_MAX };

#define RINGBUF_SIZE (1u << 18) /* степень двойки, кратная странице */

#endif
