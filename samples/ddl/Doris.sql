-- ==================================================
-- 模型：零售数据中台示例    作者：Data Model Management Tool
-- 目标数据库：Apache Doris    Schema：dw
-- ==================================================

-- 区域：贴源层（ODS）
DROP TABLE IF EXISTS dw.ods_order;

CREATE TABLE IF NOT EXISTS dw.ods_order (
  order_id BIGINT NOT NULL COMMENT '订单唯一标识',
  customer_id BIGINT NOT NULL COMMENT '客户唯一标识',
  product_id BIGINT NOT NULL COMMENT '商品唯一标识',
  order_amt DECIMAL(18,2) COMMENT '订单成交金额',
  order_time DATETIME COMMENT '下单时间',
  source_sys VARCHAR(32) COMMENT '来源业务系统'
)
ENGINE=OLAP
COMMENT='订单业务系统贴源表'
DISTRIBUTED BY HASH(order_id) BUCKETS 8;

-- 分区字段: dt，建议基路径: /data/warehouse/ods/ods_order
DROP TABLE IF EXISTS dw.ods_customer;

CREATE TABLE IF NOT EXISTS dw.ods_customer (
  customer_id BIGINT NOT NULL COMMENT '客户唯一标识',
  customer_name VARCHAR(128) NOT NULL COMMENT '客户姓名',
  mobile VARCHAR(32) COMMENT '联系电话',
  city VARCHAR(64) COMMENT '所在城市',
  register_date DATE COMMENT '客户注册日期'
)
ENGINE=OLAP
COMMENT='客户业务系统贴源表'
DISTRIBUTED BY HASH(customer_id) BUCKETS 8;

-- 区域：明细层（DWD）
DROP TABLE IF EXISTS dw.dwd_customer;

CREATE TABLE IF NOT EXISTS dw.dwd_customer (
  customer_id BIGINT NOT NULL COMMENT '客户唯一标识',
  customer_name VARCHAR(128) NOT NULL COMMENT '客户姓名',
  customer_level VARCHAR(16) COMMENT '客户等级',
  city VARCHAR(64) COMMENT '所在城市',
  register_date DATE COMMENT '客户注册日期'
)
ENGINE=OLAP
COMMENT='客户维度明细数据'
DISTRIBUTED BY HASH(customer_id) BUCKETS 8;
DROP TABLE IF EXISTS dw.dwd_order;

CREATE TABLE IF NOT EXISTS dw.dwd_order (
  order_id BIGINT NOT NULL COMMENT '订单唯一标识',
  customer_id BIGINT NOT NULL COMMENT '关联客户',
  product_id BIGINT NOT NULL COMMENT '关联商品',
  order_amt DECIMAL(18,2) COMMENT '订单成交金额',
  discount_amt DECIMAL(18,2) COMMENT '优惠金额',
  order_time DATETIME COMMENT '下单时间'
)
ENGINE=OLAP
COMMENT='订单交易明细事实'
DISTRIBUTED BY HASH(order_id) BUCKETS 8;
DROP TABLE IF EXISTS dw.dwd_product;

CREATE TABLE IF NOT EXISTS dw.dwd_product (
  product_id BIGINT NOT NULL COMMENT '商品唯一标识',
  product_name VARCHAR(128) NOT NULL COMMENT '商品名称',
  category VARCHAR(64) COMMENT '商品分类',
  unit_price DECIMAL(18,2) COMMENT '商品单价'
)
ENGINE=OLAP
COMMENT='商品维度明细数据'
DISTRIBUTED BY HASH(product_id) BUCKETS 8;

-- 区域：汇总层（DWS）
DROP TABLE IF EXISTS dw.dws_customer_sales;

CREATE TABLE IF NOT EXISTS dw.dws_customer_sales (
  customer_id BIGINT NOT NULL COMMENT '客户唯一标识',
  customer_name VARCHAR(128) NOT NULL COMMENT '客户姓名',
  order_cnt BIGINT COMMENT '累计订单数量',
  total_amt DECIMAL(18,2) COMMENT '累计销售金额',
  avg_amt DECIMAL(18,2) COMMENT '笔均销售金额',
  last_order_date DATE COMMENT '最近一次下单日期'
)
ENGINE=OLAP
COMMENT='按客户粒度的销售汇总'
DISTRIBUTED BY HASH(customer_id) BUCKETS 8;

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_customer_sales
DROP TABLE IF EXISTS dw.dws_product_sales;

CREATE TABLE IF NOT EXISTS dw.dws_product_sales (
  product_id BIGINT NOT NULL COMMENT '商品唯一标识',
  product_name VARCHAR(128) NOT NULL COMMENT '商品名称',
  sale_qty BIGINT COMMENT '累计销售数量',
  sale_amt DECIMAL(18,2) COMMENT '累计销售金额',
  stat_date DATE COMMENT '统计业务日期'
)
ENGINE=OLAP
COMMENT='按商品粒度的销售汇总'
DISTRIBUTED BY HASH(product_id) BUCKETS 8;

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_product_sales

-- 区域：应用层（ADS）
DROP TABLE IF EXISTS dw.ads_sales_overview;

CREATE TABLE IF NOT EXISTS dw.ads_sales_overview (
  stat_date DATE NOT NULL COMMENT '统计业务日期',
  channel VARCHAR(32) NOT NULL COMMENT '销售渠道',
  order_cnt BIGINT COMMENT '订单数量',
  gmv DECIMAL(18,2) COMMENT '成交总额'
)
ENGINE=OLAP
COMMENT='管理驾驶舱销售总览'
DISTRIBUTED BY HASH(stat_date) BUCKETS 8;
DROP TABLE IF EXISTS dw.ads_customer_rank;

CREATE TABLE IF NOT EXISTS dw.ads_customer_rank (
  customer_id BIGINT NOT NULL COMMENT '客户唯一标识',
  customer_name VARCHAR(128) NOT NULL COMMENT '客户姓名',
  total_amt DECIMAL(18,2) COMMENT '累计销售金额',
  rank_no INT COMMENT '价值排名'
)
ENGINE=OLAP
COMMENT='客户价值排行榜'
DISTRIBUTED BY HASH(customer_id) BUCKETS 8;

-- N:M 桥接表
DROP TABLE IF EXISTS dw.dwd_order_dwd_product_rel;

CREATE TABLE IF NOT EXISTS dw.dwd_order_dwd_product_rel (
  dwd_order_id BIGINT NOT NULL COMMENT '订单明细 主键',
  dwd_product_id BIGINT NOT NULL COMMENT '商品明细 主键'
)
ENGINE=OLAP
COMMENT='N:M 关系桥接表：订单明细 ↔ 商品明细'
DISTRIBUTED BY HASH(dwd_order_id) BUCKETS 8;

-- 脚本结束
