-- ==================================================
-- 模型：零售数据中台示例    作者：Data Model Management Tool
-- 目标数据库：Oracle Database    Schema：dw
-- ==================================================

-- 区域：贴源层（ODS）
DROP TABLE dw.ods_order CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.ods_order (
  order_id NUMBER(19) NOT NULL,
  customer_id NUMBER(19) NOT NULL,
  product_id NUMBER(19) NOT NULL,
  order_amt NUMBER(18,2),
  order_time TIMESTAMP,
  source_sys VARCHAR2(32),
  CONSTRAINT pk_ods_order PRIMARY KEY (order_id)
);

COMMENT ON TABLE dw.ods_order IS '订单业务系统贴源表';
COMMENT ON COLUMN dw.ods_order.order_id IS '订单唯一标识';
COMMENT ON COLUMN dw.ods_order.customer_id IS '客户唯一标识';
COMMENT ON COLUMN dw.ods_order.product_id IS '商品唯一标识';
COMMENT ON COLUMN dw.ods_order.order_amt IS '订单成交金额';
COMMENT ON COLUMN dw.ods_order.order_time IS '下单时间';
COMMENT ON COLUMN dw.ods_order.source_sys IS '来源业务系统';

-- 分区字段: dt，建议基路径: /data/warehouse/ods/ods_order
CREATE UNIQUE INDEX pkidx_ods_order ON dw.ods_order (order_id);
DROP TABLE dw.ods_customer CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.ods_customer (
  customer_id NUMBER(19) NOT NULL,
  customer_name VARCHAR2(128) NOT NULL,
  mobile VARCHAR2(32),
  city VARCHAR2(64),
  register_date DATE,
  CONSTRAINT pk_ods_customer PRIMARY KEY (customer_id)
);

COMMENT ON TABLE dw.ods_customer IS '客户业务系统贴源表';
COMMENT ON COLUMN dw.ods_customer.customer_id IS '客户唯一标识';
COMMENT ON COLUMN dw.ods_customer.customer_name IS '客户姓名';
COMMENT ON COLUMN dw.ods_customer.mobile IS '联系电话';
COMMENT ON COLUMN dw.ods_customer.city IS '所在城市';
COMMENT ON COLUMN dw.ods_customer.register_date IS '客户注册日期';
CREATE UNIQUE INDEX pkidx_ods_customer ON dw.ods_customer (customer_id);

-- 区域：明细层（DWD）
DROP TABLE dw.dwd_customer CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dwd_customer (
  customer_id NUMBER(19) NOT NULL,
  customer_name VARCHAR2(128) NOT NULL,
  customer_level VARCHAR2(16),
  city VARCHAR2(64),
  register_date DATE,
  CONSTRAINT pk_dwd_customer PRIMARY KEY (customer_id)
);

COMMENT ON TABLE dw.dwd_customer IS '客户维度明细数据';
COMMENT ON COLUMN dw.dwd_customer.customer_id IS '客户唯一标识';
COMMENT ON COLUMN dw.dwd_customer.customer_name IS '客户姓名';
COMMENT ON COLUMN dw.dwd_customer.customer_level IS '客户等级';
COMMENT ON COLUMN dw.dwd_customer.city IS '所在城市';
COMMENT ON COLUMN dw.dwd_customer.register_date IS '客户注册日期';
CREATE UNIQUE INDEX pkidx_dwd_customer ON dw.dwd_customer (customer_id);
DROP TABLE dw.dwd_order CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dwd_order (
  order_id NUMBER(19) NOT NULL,
  customer_id NUMBER(19) NOT NULL,
  product_id NUMBER(19) NOT NULL,
  order_amt NUMBER(18,2),
  discount_amt NUMBER(18,2),
  order_time TIMESTAMP,
  CONSTRAINT pk_dwd_order PRIMARY KEY (order_id)
);

COMMENT ON TABLE dw.dwd_order IS '订单交易明细事实';
COMMENT ON COLUMN dw.dwd_order.order_id IS '订单唯一标识';
COMMENT ON COLUMN dw.dwd_order.customer_id IS '关联客户';
COMMENT ON COLUMN dw.dwd_order.product_id IS '关联商品';
COMMENT ON COLUMN dw.dwd_order.order_amt IS '订单成交金额';
COMMENT ON COLUMN dw.dwd_order.discount_amt IS '优惠金额';
COMMENT ON COLUMN dw.dwd_order.order_time IS '下单时间';
CREATE UNIQUE INDEX pkidx_dwd_order ON dw.dwd_order (order_id);
DROP TABLE dw.dwd_product CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dwd_product (
  product_id NUMBER(19) NOT NULL,
  product_name VARCHAR2(128) NOT NULL,
  category VARCHAR2(64),
  unit_price NUMBER(18,2),
  CONSTRAINT pk_dwd_product PRIMARY KEY (product_id)
);

COMMENT ON TABLE dw.dwd_product IS '商品维度明细数据';
COMMENT ON COLUMN dw.dwd_product.product_id IS '商品唯一标识';
COMMENT ON COLUMN dw.dwd_product.product_name IS '商品名称';
COMMENT ON COLUMN dw.dwd_product.category IS '商品分类';
COMMENT ON COLUMN dw.dwd_product.unit_price IS '商品单价';
CREATE UNIQUE INDEX pkidx_dwd_product ON dw.dwd_product (product_id);

-- 区域：汇总层（DWS）
DROP TABLE dw.dws_customer_sales CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dws_customer_sales (
  customer_id NUMBER(19) NOT NULL,
  customer_name VARCHAR2(128) NOT NULL,
  order_cnt NUMBER(19),
  total_amt NUMBER(18,2),
  avg_amt NUMBER(18,2),
  last_order_date DATE,
  CONSTRAINT pk_dws_customer_sales PRIMARY KEY (customer_id)
);

COMMENT ON TABLE dw.dws_customer_sales IS '按客户粒度的销售汇总';
COMMENT ON COLUMN dw.dws_customer_sales.customer_id IS '客户唯一标识';
COMMENT ON COLUMN dw.dws_customer_sales.customer_name IS '客户姓名';
COMMENT ON COLUMN dw.dws_customer_sales.order_cnt IS '累计订单数量';
COMMENT ON COLUMN dw.dws_customer_sales.total_amt IS '累计销售金额';
COMMENT ON COLUMN dw.dws_customer_sales.avg_amt IS '笔均销售金额';
COMMENT ON COLUMN dw.dws_customer_sales.last_order_date IS '最近一次下单日期';

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_customer_sales
CREATE UNIQUE INDEX pkidx_dws_customer_sales ON dw.dws_customer_sales (customer_id);
DROP TABLE dw.dws_product_sales CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dws_product_sales (
  product_id NUMBER(19) NOT NULL,
  product_name VARCHAR2(128) NOT NULL,
  sale_qty NUMBER(19),
  sale_amt NUMBER(18,2),
  stat_date DATE,
  CONSTRAINT pk_dws_product_sales PRIMARY KEY (product_id)
);

COMMENT ON TABLE dw.dws_product_sales IS '按商品粒度的销售汇总';
COMMENT ON COLUMN dw.dws_product_sales.product_id IS '商品唯一标识';
COMMENT ON COLUMN dw.dws_product_sales.product_name IS '商品名称';
COMMENT ON COLUMN dw.dws_product_sales.sale_qty IS '累计销售数量';
COMMENT ON COLUMN dw.dws_product_sales.sale_amt IS '累计销售金额';
COMMENT ON COLUMN dw.dws_product_sales.stat_date IS '统计业务日期';

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_product_sales
CREATE UNIQUE INDEX pkidx_dws_product_sales ON dw.dws_product_sales (product_id);

-- 区域：应用层（ADS）
DROP TABLE dw.ads_sales_overview CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.ads_sales_overview (
  stat_date DATE NOT NULL,
  channel VARCHAR2(32) NOT NULL,
  order_cnt NUMBER(19),
  gmv NUMBER(18,2),
  CONSTRAINT pk_ads_sales_overview PRIMARY KEY (stat_date, channel)
);

COMMENT ON TABLE dw.ads_sales_overview IS '管理驾驶舱销售总览';
COMMENT ON COLUMN dw.ads_sales_overview.stat_date IS '统计业务日期';
COMMENT ON COLUMN dw.ads_sales_overview.channel IS '销售渠道';
COMMENT ON COLUMN dw.ads_sales_overview.order_cnt IS '订单数量';
COMMENT ON COLUMN dw.ads_sales_overview.gmv IS '成交总额';
CREATE UNIQUE INDEX pkidx_ads_sales_overview ON dw.ads_sales_overview (stat_date, channel);
DROP TABLE dw.ads_customer_rank CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.ads_customer_rank (
  customer_id NUMBER(19) NOT NULL,
  customer_name VARCHAR2(128) NOT NULL,
  total_amt NUMBER(18,2),
  rank_no NUMBER(10),
  CONSTRAINT pk_ads_customer_rank PRIMARY KEY (customer_id)
);

COMMENT ON TABLE dw.ads_customer_rank IS '客户价值排行榜';
COMMENT ON COLUMN dw.ads_customer_rank.customer_id IS '客户唯一标识';
COMMENT ON COLUMN dw.ads_customer_rank.customer_name IS '客户姓名';
COMMENT ON COLUMN dw.ads_customer_rank.total_amt IS '累计销售金额';
COMMENT ON COLUMN dw.ads_customer_rank.rank_no IS '价值排名';
CREATE UNIQUE INDEX pkidx_ads_customer_rank ON dw.ads_customer_rank (customer_id);

-- ------------------------------------------------------------------
ALTER TABLE dw.dwd_order ADD CONSTRAINT fk_dwd_order_dwd_customer FOREIGN KEY (order_id) REFERENCES dw.dwd_customer (customer_id);
ALTER TABLE dw.dws_customer_sales ADD CONSTRAINT fk_dws_customer_sales_dwd_customer FOREIGN KEY (customer_id) REFERENCES dw.dwd_customer (customer_id);
ALTER TABLE dw.dws_product_sales ADD CONSTRAINT fk_dws_product_sales_dwd_product FOREIGN KEY (product_id) REFERENCES dw.dwd_product (product_id);
ALTER TABLE dw.ads_customer_rank ADD CONSTRAINT fk_ads_customer_rank_dws_customer_sales FOREIGN KEY (customer_id) REFERENCES dw.dws_customer_sales (customer_id);
ALTER TABLE dw.dwd_order ADD CONSTRAINT fk_dwd_order_ods_order FOREIGN KEY (order_id) REFERENCES dw.ods_order (order_id);

-- N:M 桥接表
DROP TABLE dw.dwd_order_dwd_product_rel CASCADE CONSTRAINTS PURGE;

CREATE TABLE dw.dwd_order_dwd_product_rel (
  dwd_order_id NUMBER(19) NOT NULL,
  dwd_product_id NUMBER(19) NOT NULL,
  CONSTRAINT pk_dwd_order_dwd_product_rel PRIMARY KEY (dwd_order_id, dwd_product_id)
);

COMMENT ON TABLE dw.dwd_order_dwd_product_rel IS 'N:M 关系桥接表：订单明细 ↔ 商品明细';
COMMENT ON COLUMN dw.dwd_order_dwd_product_rel.dwd_order_id IS '订单明细 主键';
COMMENT ON COLUMN dw.dwd_order_dwd_product_rel.dwd_product_id IS '商品明细 主键';
ALTER TABLE dw.dwd_order_dwd_product_rel ADD CONSTRAINT fk_dwd_order_dwd_product_rel_dwd_order FOREIGN KEY (dwd_order_id) REFERENCES dw.dwd_order (order_id);
ALTER TABLE dw.dwd_order_dwd_product_rel ADD CONSTRAINT fk_dwd_order_dwd_product_rel_dwd_product FOREIGN KEY (dwd_product_id) REFERENCES dw.dwd_product (product_id);

-- 脚本结束
