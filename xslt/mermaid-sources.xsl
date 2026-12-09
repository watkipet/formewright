<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="yes"/>
  <xsl:template match="/">
    <diagrams>
      <xsl:for-each-group select="Pandoc/blocks//CodeBlock[contains-token(@class, 'mermaid')]"
                          group-by="string(@id)">
        <xsl:if test="count(current-group()) ne 1
          or not(matches(current-grouping-key(), '^[a-zA-Z0-9_-][a-zA-Z0-9_.-]*$'))
          or not(normalize-space(@caption)) or not(normalize-space())">
          <xsl:message terminate="yes">A Mermaid block requires a unique file-safe ID, caption and diagram source.</xsl:message>
        </xsl:if>
        <xsl:variable name="source" select="current-grouping-key() || '.mmd'"/>
        <diagram id="{@id}" source="{$source}"/>
        <xsl:result-document href="{$source}" method="text"><xsl:value-of select="."/></xsl:result-document>
      </xsl:for-each-group>
    </diagrams>
  </xsl:template>
</xsl:stylesheet>
