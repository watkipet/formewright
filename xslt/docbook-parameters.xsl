<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:db="urn:generated-stylesheet" exclude-result-prefixes="#all">
  <xsl:namespace-alias stylesheet-prefix="db" result-prefix="xsl"/>
  <xsl:output method="xml" indent="yes"/>
  <xsl:param name="docbook-uri" required="yes"/>
  <xsl:param name="layout-uri" required="yes"/>
  <xsl:param name="style-uri" required="yes"/>
  <xsl:variable name="page" select="doc($layout-uri)/layout/page"/>
  <xsl:variable name="style" select="doc($style-uri)/style"/>
  <xsl:template match="/">
    <db:stylesheet version="1.0">
      <db:import href="{$docbook-uri}"/>
      <db:param name="page.width"><xsl:value-of select="$page/@width-mm || 'mm'"/></db:param>
      <db:param name="page.height"><xsl:value-of select="$page/@height-mm || 'mm'"/></db:param>
      <db:param name="page.margin.top"><xsl:value-of select="$page/@margin-mm || 'mm'"/></db:param>
      <db:param name="page.margin.bottom"><xsl:value-of select="$page/@margin-mm || 'mm'"/></db:param>
      <db:param name="page.margin.inner"><xsl:value-of select="$page/@margin-mm || 'mm'"/></db:param>
      <db:param name="page.margin.outer"><xsl:value-of select="$page/@margin-mm || 'mm'"/></db:param>
      <db:param name="body.font.family"><xsl:value-of select="$style/@body-font || ', Formewright Unicode'"/></db:param>
      <db:param name="title.font.family">sans-serif, Formewright Unicode</db:param>
      <db:param name="monospace.font.family">monospace, Formewright Unicode</db:param>
      <db:param name="body.font.master"><xsl:value-of select="$style/@body-size-pt"/></db:param>
      <db:param name="generate.toc"/>
      <db:param name="fop1.extensions" select="1"/>
      <db:param name="section.autolabel" select="0"/>
      <db:param name="formal.title.placement">figure after</db:param>
      <db:param name="figure.title.properties"/>
      <db:param name="figure.label.includes.component.label" select="0"/>
      <db:template match="*[local-name()='figure']" mode="label.markup"/>
      <db:template match="*[local-name()='figure']" mode="object.title.markup">
        <db:apply-templates select="*[local-name()='title']/node()"/>
      </db:template>
      <db:template name="header.content"/>
      <db:template name="footer.content"/>
      <db:attribute-set name="root.properties">
        <db:attribute name="color"><xsl:value-of select="$style/@text-color"/></db:attribute>
      </db:attribute-set>
      <db:attribute-set name="section.title.properties">
        <db:attribute name="color"><xsl:value-of select="$style/@heading-color"/></db:attribute>
      </db:attribute-set>
      <db:attribute-set name="xref.properties">
        <db:attribute name="color"><xsl:value-of select="$style/@link-color"/></db:attribute>
      </db:attribute-set>
    </db:stylesheet>
  </xsl:template>
</xsl:stylesheet>
